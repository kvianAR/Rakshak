// SPDX-License-Identifier: GPL-3.0-only
package main

import (
	"context"
	"net/http"
	"sync"
	"time"

	"github.com/coder/websocket"
)

type room struct {
	peers  [2]*websocket.Conn
	ready  chan struct{}
	done   chan struct{}
	cancel sync.Once
}

type relayServer struct {
	mu    sync.Mutex
	rooms map[string]*room
	slots chan struct{}
}

func newRelayServer() *relayServer {
	return &relayServer{rooms: make(map[string]*room), slots: make(chan struct{}, 32)}
}

func (s *relayServer) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	key := r.URL.Query().Get("room")
	role := r.URL.Query().Get("role")
	if _, ok := decodeSecret(key); r.URL.Path != "/v1/relay" || !ok || (role != "0" && role != "1") {
		http.NotFound(w, r)
		return
	}
	select {
	case s.slots <- struct{}{}:
		defer func() { <-s.slots }()
	default:
		http.Error(w, "Relay busy", http.StatusServiceUnavailable)
		return
	}

	conn, err := websocket.Accept(w, r, nil)
	if err != nil {
		return
	}
	defer conn.CloseNow()
	conn.SetReadLimit(maxMessage)

	index := int(role[0] - '0')
	s.mu.Lock()
	pair := s.rooms[key]
	if pair == nil {
		pair = &room{ready: make(chan struct{}), done: make(chan struct{})}
		s.rooms[key] = pair
	}
	if pair.peers[index] != nil {
		s.mu.Unlock()
		return
	}
	pair.peers[index] = conn
	if pair.peers[1-index] != nil {
		close(pair.ready)
	}
	s.mu.Unlock()
	defer func() {
		s.mu.Lock()
		if s.rooms[key] == pair {
			delete(s.rooms, key)
		}
		s.mu.Unlock()
		pair.cancel.Do(func() { close(pair.done) })
	}()

	ctx, cancel := context.WithCancel(r.Context())
	defer cancel()
	// Read while the room is waiting so control frames and peer disconnects
	// are processed even before there is another socket to forward to.
	incoming := make(chan []byte, 1)
	go func() {
		defer cancel()
		for {
			kind, data, err := conn.Read(ctx)
			if err != nil || kind != websocket.MessageBinary {
				return
			}
			select {
			case incoming <- data:
			case <-ctx.Done():
				return
			}
		}
	}()

	wait := time.NewTimer(35 * time.Second)
	defer wait.Stop()
	select {
	case <-pair.ready:
	case <-pair.done:
		return
	case <-wait.C:
		return
	case <-ctx.Done():
		return
	}

	other := pair.peers[1-index]
	for {
		select {
		case <-ctx.Done():
			return
		case <-pair.done:
			return
		case data := <-incoming:
			writeCtx, stop := context.WithTimeout(ctx, 15*time.Second)
			err := other.Write(writeCtx, websocket.MessageBinary, data)
			stop()
			if err != nil {
				return
			}
		}
	}
}
