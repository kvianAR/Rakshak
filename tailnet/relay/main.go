// SPDX-License-Identifier: GPL-3.0-only
package main

import (
	"bufio"
	"context"
	"crypto/rand"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"strconv"
	"strings"
	"time"
	"unicode/utf8"

	"github.com/coder/websocket"
)

type message struct {
	Op    string `json:"op"`
	URL   string `json:"url,omitempty"`
	Code  string `json:"code,omitempty"`
	Role  byte   `json:"role,omitempty"`
	Kind  string `json:"kind,omitempty"`
	Data  string `json:"data,omitempty"`
	State string `json:"state,omitempty"`
}

func main() {
	if len(os.Args) < 2 {
		fmt.Fprintln(os.Stderr, "Usage: rakshak-relay serve [--listen 127.0.0.1:8787] or client")
		os.Exit(2)
	}
	switch os.Args[1] {
	case "client":
		client(os.Stdin, os.Stdout, &http.Client{CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }})
	case "serve":
		args := flag.NewFlagSet("serve", flag.ExitOnError)
		addr := args.String("listen", "127.0.0.1:8787", "HTTP address behind a TLS reverse proxy")
		_ = args.Parse(os.Args[2:])
		server := &http.Server{Addr: *addr, Handler: newRelayServer(), ReadHeaderTimeout: 5 * time.Second}
		fmt.Fprintln(os.Stderr, server.ListenAndServe())
		os.Exit(1)
	default:
		os.Exit(2)
	}
}

func client(input io.Reader, output io.Writer, httpClient *http.Client) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	inbox := make(chan message)
	go func() {
		defer cancel()
		scanner := bufio.NewScanner(input)
		scanner.Buffer(make([]byte, 4096), (maxImage*4/3)+4096)
		for scanner.Scan() {
			var command message
			if json.Unmarshal(scanner.Bytes(), &command) == nil {
				select {
				case inbox <- command:
				case <-ctx.Done():
					return
				}
			}
		}
	}()
	encoder := json.NewEncoder(output)
	emit := func(event message) { _ = encoder.Encode(event) }

	var start message
	select {
	case start = <-inbox:
	case <-ctx.Done():
		return
	}
	target, err := url.Parse(start.URL)
	if err != nil || target.Scheme != "wss" || target.Hostname() == "" || target.User != nil || target.RawQuery != "" || target.Fragment != "" {
		emit(message{Op: "status", State: "invalidServer"})
		return
	}

	secret, valid := decodeSecret(start.Code)
	pairing := start.Op != "resume"
	if start.Op == "host" {
		secret = make([]byte, 32)
		if _, err := rand.Read(secret); err != nil {
			emit(message{Op: "status", State: "error"})
			return
		}
		start.Role = 0
		emit(message{Op: "invite", Code: encoding.EncodeToString(secret)})
	} else if !valid || start.Role > 1 || (start.Op != "join" && start.Op != "resume") {
		emit(message{Op: "status", State: "invalidCode"})
		return
	}
	if start.Op == "join" {
		start.Role = 1
	}

	deadline := time.Now().Add(5 * time.Minute)
	for ctx.Err() == nil {
		connectCtx := ctx
		stop := func() {}
		if pairing {
			connectCtx, stop = context.WithDeadline(ctx, deadline)
		}
		if connectCtx.Err() != nil {
			stop()
			emit(message{Op: "status", State: "expired"})
			return
		}
		emit(message{Op: "status", State: "connecting"})
		err := connect(connectCtx, httpClient, *target, secret, start.Role, pairing, inbox, func(newKey []byte) {
			secret, pairing = newKey, false
			emit(message{Op: "paired", Code: encoding.EncodeToString(secret), Role: start.Role})
		}, emit)
		stop()
		if errors.Is(err, errDeclined) {
			emit(message{Op: "status", State: "declined"})
			return
		}
		if pairing && time.Now().After(deadline) {
			emit(message{Op: "status", State: "expired"})
			return
		}
		emit(message{Op: "status", State: "offline"})
		delay := time.NewTimer(2 * time.Second)
	wait:
		for {
			select {
			case <-ctx.Done():
				delay.Stop()
				return
			case <-delay.C:
				break wait
			case <-inbox: // Commands made while disconnected must not be replayed.
			}
		}
	}
}

var errDeclined = errors.New("pairing declined")

func connect(ctx context.Context, httpClient *http.Client, target url.URL, secret []byte, role byte, pairing bool, inbox <-chan message, paired func([]byte), emit func(message)) error {
	target.Path = strings.TrimRight(target.Path, "/") + "/v1/relay"
	target.RawPath = ""
	query := url.Values{"room": {encoding.EncodeToString(derive(secret, nil, "room", 32))}, "role": {strconv.Itoa(int(role))}}
	target.RawQuery = query.Encode()
	dial, cancel := context.WithTimeout(ctx, 10*time.Second)
	conn, _, err := websocket.Dial(dial, target.String(), &websocket.DialOptions{HTTPClient: httpClient})
	cancel()
	if err != nil {
		return err
	}
	defer conn.CloseNow()
	conn.SetReadLimit(maxMessage)
	write := func(data []byte) error {
		timeout, stop := context.WithTimeout(ctx, 15*time.Second)
		defer stop()
		return conn.Write(timeout, websocket.MessageBinary, data)
	}
	handshake, err := newHandshake(secret, role)
	if err != nil {
		return err
	}
	if err := write(handshake.hello); err != nil {
		return err
	}

	netCtx, stop := context.WithCancel(ctx)
	defer stop()
	type read struct {
		data []byte
		err  error
	}
	incoming := make(chan read)
	go func() {
		for {
			kind, data, err := conn.Read(netCtx)
			if err == nil && kind != websocket.MessageBinary {
				err = errors.New("unexpected frame")
			}
			select {
			case incoming <- read{data, err}:
			case <-netCtx.Done():
				return
			}
			if err != nil {
				return
			}
		}
	}()
	var secure *session
	var committed <-chan time.Time
	localOK, peerOK := !pairing, !pairing
	go func() {
		ping := time.NewTicker(20 * time.Second)
		defer ping.Stop()
		for {
			select {
			case <-netCtx.Done():
				return
			case <-ping.C:
				timeout, done := context.WithTimeout(netCtx, 10*time.Second)
				err := conn.Ping(timeout)
				done()
				if err != nil {
					stop()
					return
				}
			}
		}
	}()
	for {
		select {
		case <-netCtx.Done():
			return netCtx.Err()
		case <-committed:
			return nil
		case cmd := <-inbox:
			switch {
			case pairing && cmd.Op == "decline":
				return errDeclined
			case pairing && secure != nil && cmd.Op == "approve" && !localOK:
				if cmd.Code != secure.verification {
					continue
				}
				if err := write(secure.seal([]byte{approve})); err != nil {
					return err
				}
				localOK = true
			case secure != nil && !pairing && cmd.Op == "clipboard":
				packet := clipboardPacket(cmd)
				if packet == nil {
					continue
				}
				if err := write(secure.seal(packet)); err != nil {
					return err
				}
			}
		case item := <-incoming:
			if item.err != nil {
				return item.err
			}
			if secure == nil {
				secure, err = handshake.finish(secret, item.data)
				if err != nil {
					return err
				}
				if pairing {
					emit(message{Op: "verify", Code: secure.verification})
				} else {
					emit(message{Op: "status", State: "connected"})
				}
				continue
			}
			payload, err := secure.open(item.data)
			if err != nil || len(payload) == 0 {
				return errors.New("invalid protected frame")
			}
			switch {
			case pairing && len(payload) == 1 && payload[0] == approve && !peerOK:
				peerOK = true
			case !pairing && payload[0] == textItem && len(payload) <= maxText+1 && utf8.Valid(payload[1:]):
				emit(message{Op: "clipboard", Kind: "text", Data: string(payload[1:])})
			case !pairing && payload[0] == imageItem && len(payload) <= maxImage+1:
				emit(message{Op: "clipboard", Kind: "image", Data: encoding.EncodeToString(payload[1:])})
			default:
				return errors.New("unexpected protected message")
			}
		}
		if pairing && localOK && peerOK && committed == nil {
			paired(secure.pairKey)
			// Close the invitation once outstanding approval bytes have been delivered.
			committed = time.After(750 * time.Millisecond)
		}
	}
}

func clipboardPacket(cmd message) []byte {
	if cmd.Data == "" {
		return nil
	}
	switch cmd.Kind {
	case "text":
		if len(cmd.Data) <= maxText {
			return append([]byte{textItem}, cmd.Data...)
		}
	case "image":
		data, err := encoding.Strict().DecodeString(cmd.Data)
		if err == nil && len(data) <= maxImage {
			return append([]byte{imageItem}, data...)
		}
	}
	return nil
}
