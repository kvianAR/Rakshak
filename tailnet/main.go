// SPDX-License-Identifier: BSD-3-Clause
package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/base64"
	"encoding/json"
	"errors"
	"flag"
	"io"
	"net"
	"net/netip"
	"os"
	"sort"
	"strconv"
	"strings"
	"sync"
	"time"

	"tailscale.com/envknob"
	"tailscale.com/net/socks5"
	"tailscale.com/tsnet"
)

const discoveryPort = 1716
const maxIdentity = 8192

var overlayIPv4 = netip.MustParsePrefix("100.64.0.0/10")

type command struct {
	Op    string
	Token string
	IP    string
	Data  string
	Port  uint16
}

type peer struct {
	Name   string `json:"name"`
	IP     string `json:"ip"`
	Online bool   `json:"online"`
}

type event struct {
	Op      string `json:"op"`
	State   string `json:"state,omitempty"`
	URL     string `json:"url,omitempty"`
	IP      string `json:"ip,omitempty"`
	Data    string `json:"data,omitempty"`
	Port    int    `json:"port,omitempty"`
	Peers   []peer `json:"peers,omitempty"`
	Network string `json:"network,omitempty"`
}

func main() {
	dir := flag.String("state-dir", "", "private state directory")
	hostname := flag.String("hostname", "", "node name")
	port := flag.Uint("local-port", 0, "loopback receive port")
	flag.Parse()

	encoder := json.NewEncoder(os.Stdout)
	var outputMu sync.Mutex
	emit := func(e event) {
		outputMu.Lock()
		defer outputMu.Unlock()
		_ = encoder.Encode(e)
	}

	err := run(*dir, *hostname, uint16(*port), emit)
	if err != nil {
		// Never include SDK errors containing URLs, hostnames, or credentials.
		emit(event{Op: "status", State: "Error"})
		os.Exit(1)
	}
}

func run(dir, hostname string, localPort uint16, emit func(event)) error {
	if dir == "" || hostname == "" || localPort == 0 {
		return errors.New("missing arguments")
	}
	input := bufio.NewScanner(os.Stdin)
	input.Buffer(make([]byte, 4096), 32*1024)
	var init command
	if !input.Scan() || json.Unmarshal(input.Bytes(), &init) != nil || init.Op != "initialize" || len(init.Token) != 64 {
		return errors.New("missing initialization")
	}
	if err := os.MkdirAll(dir, 0700); err != nil {
		return err
	}
	if err := os.Chmod(dir, 0700); err != nil {
		return err
	}

	envknob.SetNoLogsNoSupport()
	quiet := func(string, ...any) {}
	node := &tsnet.Server{Dir: dir, Hostname: hostname, Logf: quiet, UserLogf: quiet}
	if err := node.Start(); err != nil {
		return err
	}
	defer node.Close()
	client, err := node.LocalClient()
	if err != nil {
		return err
	}
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()

	proxy, err := net.Listen("tcp4", "127.0.0.1:0")
	if err != nil {
		return err
	}
	defer proxy.Close()
	socks := &socks5.Server{
		Username: "rakshak", Password: init.Token, Logf: quiet,
		Dialer: func(c context.Context, network, address string) (net.Conn, error) {
			ap, err := netip.ParseAddrPort(address)
			if err != nil || network != "tcp" || !overlayIPv4.Contains(ap.Addr()) || ap.Port() < 1716 || ap.Port() > 1764 {
				return nil, errors.New("invalid overlay destination")
			}
			deadline, done := context.WithTimeout(c, 12*time.Second)
			defer done()
			return node.Dial(deadline, network, address)
		},
	}
	go socks.Serve(proxy)

	var ports sync.Map
	// Only active, explicitly registered payload listeners are reachable.
	unregister := node.RegisterFallbackTCPHandler(func(src, dst netip.AddrPort) (func(net.Conn), bool) {
		if !overlayIPv4.Contains(src.Addr().Unmap()) || !overlayIPv4.Contains(dst.Addr().Unmap()) {
			return nil, false
		}
		remote, ok := ports.Load(dst.Port())
		if !ok || remote != src.Addr().Unmap() {
			return nil, false
		}
		return func(in net.Conn) { forward(in, dst.Port(), "") }, true
	})
	defer unregister()

	listener, err := node.Listen("tcp4", ":"+strconv.Itoa(discoveryPort))
	if err != nil {
		return err
	}
	defer listener.Close()
	identitySlots := make(chan struct{}, 48)
	go func() {
		for {
			in, err := listener.Accept()
			if err != nil {
				return
			}
			select {
			case identitySlots <- struct{}{}:
			default:
				in.Close()
				continue
			}
			go func() {
				defer func() { <-identitySlots }()
				remote, err := netip.ParseAddrPort(in.RemoteAddr().String())
				if err != nil || !overlayIPv4.Contains(remote.Addr().Unmap()) {
					in.Close()
					return
				}
				forward(in, localPort, init.Token+" "+remote.Addr().Unmap().String()+"\n")
			}()
		}
	}()

	emit(event{Op: "ready", Port: proxy.Addr().(*net.TCPAddr).Port})
	commands := make(chan command)
	go func() {
		defer close(commands)
		for input.Scan() {
			var c command
			if json.Unmarshal(input.Bytes(), &c) == nil {
				select {
				case commands <- c:
				case <-ctx.Done():
					return
				}
			}
		}
	}()

	var udp net.PacketConn
	var currentIP netip.Addr
	var last []byte
	var loggedIn bool
	defer func() {
		if udp != nil {
			udp.Close()
		}
	}()
	ticker := time.NewTicker(2 * time.Second)
	defer ticker.Stop()
	for {
		select {
		case c, ok := <-commands:
			if !ok || c.Op == "stop" {
				return nil
			}
			switch c.Op {
			case "login":
				loginCtx, done := context.WithTimeout(ctx, 6*time.Second)
				_ = client.StartLoginInteractive(loginCtx)
				done()
			case "logout":
				logoutCtx, done := context.WithTimeout(ctx, 6*time.Second)
				if client.Logout(logoutCtx) != nil {
					done()
					return errors.New("logout failed")
				}
				done()
				emit(event{Op: "status", State: "SignedOut"})
				return nil
			case "identity":
				data, err := base64.StdEncoding.DecodeString(c.Data)
				ip, valid := parseOverlayIP(c.IP)
				if err == nil && valid && udp != nil && len(data) > 0 && len(data) <= maxIdentity {
					_ = udp.SetWriteDeadline(time.Now().Add(500 * time.Millisecond))
					_, _ = udp.WriteTo(data, net.UDPAddrFromAddrPort(netip.AddrPortFrom(ip, discoveryPort)))
				}
			case "register":
				if ip, valid := parseOverlayIP(c.IP); valid && c.Port >= 1739 && c.Port <= 1764 {
					ports.Store(c.Port, ip)
					emit(event{Op: "registered", Port: int(c.Port)})
				}
			case "unregister":
				ports.Delete(c.Port)
			}
		case <-ticker.C:
			statusCtx, done := context.WithTimeout(ctx, 1500*time.Millisecond)
			status, err := client.Status(statusCtx)
			done()
			if err != nil {
				continue
			}
			snapshot := event{Op: "status", State: status.BackendState, URL: status.AuthURL}
			if status.BackendState == "Running" {
				loggedIn = true
				if network := status.CurrentTailnet; network != nil {
					snapshot.Network = network.MagicDNSSuffix
					if snapshot.Network == "" {
						snapshot.Network = network.Name
					}
				}
				for _, ip := range status.TailscaleIPs {
					if overlayIPv4.Contains(ip) {
						snapshot.IP = ip.String()
						if currentIP != ip || udp == nil {
							if udp != nil {
								udp.Close()
							}
							udp, err = node.ListenPacket("udp4", netip.AddrPortFrom(ip, discoveryPort).String())
							currentIP = ip
							if err != nil {
								snapshot.State = "Error"
							} else {
								go readIdentities(udp, emit)
							}
						}
						break
					}
				}
				for _, entry := range status.Peer {
					for _, ip := range entry.TailscaleIPs {
						if overlayIPv4.Contains(ip) {
							name := strings.TrimSuffix(entry.DNSName, ".")
							if name == "" {
								name = entry.HostName
							}
							snapshot.Peers = append(snapshot.Peers, peer{Name: name, IP: ip.String(), Online: entry.Online})
							break
						}
					}
				}
				sort.Slice(snapshot.Peers, func(i, j int) bool { return snapshot.Peers[i].Name < snapshot.Peers[j].Name })
				if len(snapshot.Peers) > 512 {
					snapshot.Peers = snapshot.Peers[:512]
				}
			} else if udp != nil {
				udp.Close()
				udp = nil
			}
			if loggedIn && snapshot.State != "Running" {
				ports.Clear()
				loggedIn = false
			}
			wire, _ := json.Marshal(snapshot)
			if !bytes.Equal(wire, last) {
				last = wire
				emit(snapshot)
			}
		}
	}
}

func parseOverlayIP(s string) (netip.Addr, bool) {
	ip, err := netip.ParseAddr(s)
	return ip, err == nil && overlayIPv4.Contains(ip)
}

func readIdentities(udp net.PacketConn, emit func(event)) {
	buffer := make([]byte, maxIdentity+1)
	for {
		n, address, err := udp.ReadFrom(buffer)
		if err != nil {
			return
		}
		ap, err := netip.ParseAddrPort(address.String())
		if err == nil && overlayIPv4.Contains(ap.Addr()) && n > 0 && n <= maxIdentity {
			emit(event{Op: "identity", IP: ap.Addr().String(), Data: base64.StdEncoding.EncodeToString(buffer[:n])})
		}
	}
}

func forward(peer net.Conn, port uint16, preamble string) {
	defer peer.Close()
	local, err := net.DialTimeout("tcp4", net.JoinHostPort("127.0.0.1", strconv.Itoa(int(port))), 2*time.Second)
	if err != nil {
		return
	}
	defer local.Close()
	if preamble != "" {
		if _, err := io.WriteString(local, preamble); err != nil {
			return
		}
	}
	done := make(chan struct{})
	go func() {
		defer close(done)
		_, _ = io.Copy(local, peer)
		_ = local.(*net.TCPConn).CloseWrite()
	}()
	_, _ = io.Copy(peer, local)
	_ = peer.Close()
	<-done
}
