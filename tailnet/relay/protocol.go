// SPDX-License-Identifier: GPL-3.0-only
package main

import (
	"crypto/aes"
	"crypto/cipher"
	"crypto/ecdh"
	"crypto/hkdf"
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/binary"
	"errors"
)

const (
	contextLabel      = "rakshak-relay-v1/"
	maxImage          = 8 << 20
	maxText           = 1 << 20
	maxMessage        = maxImage + 64
	approve      byte = 1
	textItem     byte = 2
	imageItem    byte = 3
)

var encoding = base64.RawURLEncoding

func decodeSecret(code string) ([]byte, bool) {
	key, err := encoding.Strict().DecodeString(code)
	return key, err == nil && len(key) == 32
}

func digest(key, message []byte) []byte {
	mac := hmac.New(sha256.New, key)
	mac.Write(message)
	return mac.Sum(nil)
}

func derive(secret, salt []byte, info string, length int) []byte {
	key, err := hkdf.Key(sha256.New, secret, salt, contextLabel+info, length)
	if err != nil {
		panic(err) // All inputs and lengths used here are fixed and supported.
	}
	return key
}

type handshake struct {
	private *ecdh.PrivateKey
	hello   []byte
	role    byte
}

func newHandshake(secret []byte, role byte) (handshake, error) {
	private, err := ecdh.X25519().GenerateKey(rand.Reader)
	if err != nil {
		return handshake{}, err
	}
	hello := append([]byte{role}, private.PublicKey().Bytes()...)
	hello = append(hello, digest(secret, append([]byte(contextLabel+"hello"), hello...))...)
	return handshake{private, hello, role}, nil
}

type session struct {
	send, receive  cipher.AEAD
	sent, received uint64
	pairKey        []byte
	verification   string
}

func (h handshake) finish(secret, peer []byte) (*session, error) {
	if len(peer) != 65 || peer[0] != 1-h.role ||
		!hmac.Equal(peer[33:], digest(secret, append([]byte(contextLabel+"hello"), peer[:33]...))) {
		return nil, errors.New("could not authenticate peer")
	}
	public, err := ecdh.X25519().NewPublicKey(peer[1:33])
	if err != nil {
		return nil, err
	}
	shared, err := h.private.ECDH(public)
	if err != nil {
		return nil, err
	}
	first, second := h.hello, peer
	if h.role == 1 {
		first, second = second, first
	}
	transcript := append(append([]byte{}, first...), second...)
	material := derive(shared, digest(secret, transcript), "session", 102)
	makeAEAD := func(key []byte) (cipher.AEAD, error) {
		block, err := aes.NewCipher(key)
		if err != nil {
			return nil, err
		}
		return cipher.NewGCM(block)
	}
	send, err := makeAEAD(material[int(h.role)*32 : int(h.role)*32+32])
	if err != nil {
		return nil, err
	}
	receive, err := makeAEAD(material[int(1-h.role)*32 : int(1-h.role)*32+32])
	if err != nil {
		return nil, err
	}
	return &session{send: send, receive: receive, pairKey: material[64:96], verification: encoding.EncodeToString(material[96:])}, nil
}

func nonce(counter uint64) []byte {
	var bytes [12]byte
	binary.BigEndian.PutUint64(bytes[4:], counter)
	return bytes[:]
}

func (s *session) seal(payload []byte) []byte {
	s.sent++
	return s.send.Seal(nil, nonce(s.sent), payload, nil)
}

func (s *session) open(payload []byte) ([]byte, error) {
	message, err := s.receive.Open(nil, nonce(s.received+1), payload, nil)
	if err == nil {
		s.received++
	}
	return message, err
}
