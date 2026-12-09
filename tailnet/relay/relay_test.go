// SPDX-License-Identifier: GPL-3.0-only
package main

import (
	"bytes"
	"context"
	"encoding/json"
	"io"
	"net/http/httptest"
	"strings"
	"testing"
	"time"

	"github.com/coder/websocket"
)

func TestAuthenticatedSessionRejectsTamperingAndReplay(t *testing.T) {
	key := bytes.Repeat([]byte{42}, 32)
	a, err := newHandshake(key, 0)
	if err != nil {
		t.Fatal(err)
	}
	b, err := newHandshake(key, 1)
	if err != nil {
		t.Fatal(err)
	}
	if _, err := a.finish(bytes.Repeat([]byte{41}, 32), b.hello); err == nil {
		t.Fatal("accepted wrong invitation")
	}
	one, err := a.finish(key, b.hello)
	if err != nil {
		t.Fatal(err)
	}
	two, err := b.finish(key, a.hello)
	if err != nil {
		t.Fatal(err)
	}
	if one.verification != two.verification || !bytes.Equal(one.pairKey, two.pairKey) {
		t.Fatal("devices derived different pairing information")
	}
	sealed := one.seal([]byte("clipboard fixture"))
	altered := bytes.Clone(sealed)
	altered[0] ^= 1
	if _, err := two.open(altered); err == nil {
		t.Fatal("accepted modified ciphertext")
	}
	if data, err := two.open(sealed); err != nil || string(data) != "clipboard fixture" {
		t.Fatal("authentic clipboard message failed")
	}
	if _, err := two.open(sealed); err == nil {
		t.Fatal("accepted replay")
	}
}

func TestRelayPairsAndTransfersBothDirections(t *testing.T) {
	server := httptest.NewTLSServer(newRelayServer())
	defer server.Close()

	ctx, cancel := context.WithTimeout(context.Background(), 18*time.Second)
	defer cancel()
	type peer struct {
		send   func(message)
		events chan message
		close  func()
	}
	startPeer := func() peer {
		in, input := io.Pipe()
		out, output := io.Pipe()
		events := make(chan message, 12)
		go func() {
			defer output.Close()
			client(in, output, server.Client())
		}()
		go func() {
			defer close(events)
			decoder := json.NewDecoder(out)
			for {
				var event message
				if decoder.Decode(&event) != nil {
					return
				}
				select {
				case events <- event:
				case <-ctx.Done():
					return
				}
			}
		}()
		return peer{func(command message) {
			t.Helper()
			if err := json.NewEncoder(input).Encode(command); err != nil {
				t.Fatal(err)
			}
		}, events, func() { input.Close(); out.Close() }}
	}
	await := func(p peer, op, state string) message {
		t.Helper()
		for {
			select {
			case event, ok := <-p.events:
				if !ok {
					t.Fatal("client exited before " + op + " " + state)
				}
				if event.Op == "clipboard" && op != "clipboard" {
					t.Fatal("clipboard delivered before transfer phase")
				}
				if event.Op == op && (state == "" || event.State == state) {
					return event
				}
			case <-ctx.Done():
				t.Fatal("timed out waiting for " + op + " " + state)
			}
		}
	}

	a, b := startPeer(), startPeer()
	defer a.close()
	defer b.close()
	url := "wss" + strings.TrimPrefix(server.URL, "https")
	a.send(message{Op: "host", URL: url})
	invite := await(a, "invite", "")
	b.send(message{Op: "join", URL: url, Code: invite.Code})
	codeA := await(a, "verify", "").Code
	codeB := await(b, "verify", "").Code
	if codeA == "" || codeA != codeB {
		t.Fatal("verification codes differ")
	}
	a.send(message{Op: "approve", Code: codeA})
	a.send(message{Op: "clipboard", Kind: "text", Data: "unapproved clipboard"})
	b.send(message{Op: "approve", Code: codeB})
	pairA := await(a, "paired", "")
	pairB := await(b, "paired", "")
	if pairA.Code != pairB.Code || pairA.Code == invite.Code {
		t.Fatal("invitation was not rotated to a shared pairing key")
	}
	await(a, "status", "connected")
	await(b, "status", "connected")
	a.send(message{Op: "clipboard", Kind: "text", Data: "test हिंदी 🧪"})
	if got := await(b, "clipboard", ""); got.Kind != "text" || got.Data != "test हिंदी 🧪" {
		t.Fatalf("incorrect received text: %+v", got)
	}
	image := encoding.EncodeToString([]byte{1, 2, 3, 255, 0})
	b.send(message{Op: "clipboard", Kind: "image", Data: image})
	if got := await(a, "clipboard", ""); got.Kind != "image" || got.Data != image {
		t.Fatalf("incorrect received image payload: %+v", got)
	}

	b.close()
	b = startPeer()
	defer b.close()
	b.send(message{Op: "resume", URL: url, Code: pairB.Code, Role: pairB.Role})
	await(b, "status", "connected")
	await(a, "status", "connected")
	b.send(message{Op: "clipboard", Kind: "text", Data: "after reconnect"})
	if got := await(a, "clipboard", ""); got.Data != "after reconnect" {
		t.Fatalf("incorrect text after reconnect: %+v", got)
	}
}

func TestWaitingRelayPeerHandlesHeartbeatAndDisconnect(t *testing.T) {
	handler := newRelayServer()
	server := httptest.NewTLSServer(handler)
	defer server.Close()

	ctx, cancel := context.WithTimeout(context.Background(), 3*time.Second)
	defer cancel()
	key := encoding.EncodeToString(bytes.Repeat([]byte{37}, 32))
	url := "wss" + strings.TrimPrefix(server.URL, "https") + "/v1/relay?room=" + key + "&role=0"
	conn, _, err := websocket.Dial(ctx, url, &websocket.DialOptions{HTTPClient: server.Client()})
	if err != nil {
		t.Fatal(err)
	}
	defer conn.CloseNow()
	go func() { _, _, _ = conn.Read(ctx) }()
	// The invitation hello waits for the remote peer. WebSocket control
	// traffic must continue while that frame is queued.
	if err := conn.Write(ctx, websocket.MessageBinary, []byte("invitation hello")); err != nil {
		t.Fatal(err)
	}
	if err := conn.Ping(ctx); err != nil {
		t.Fatalf("waiting peer did not receive pong: %v", err)
	}
	_ = conn.CloseNow()

	retry := time.NewTicker(10 * time.Millisecond)
	defer retry.Stop()
	for {
		handler.mu.Lock()
		_, exists := handler.rooms[key]
		handler.mu.Unlock()
		if !exists {
			return
		}
		select {
		case <-retry.C:
		case <-ctx.Done():
			t.Fatal("closed peer still occupies the pairing room")
		}
	}
}
