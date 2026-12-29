package main

import (
	"fmt"
	"sync"
	"time"

	"github.com/xjasonlyu/tun2socks/v2/engine"
)

var androidTunMu sync.Mutex

func startTunFD(socksPort, fd int) error {
	androidTunMu.Lock()
	defer androidTunMu.Unlock()
	engine.Insert(&engine.Key{
		MTU:                      1500,
		Proxy:                    fmt.Sprintf("socks5://127.0.0.1:%d", socksPort),
		Device:                   fmt.Sprintf("fd://%d", fd),
		LogLevel:                 "error",
		UDPTimeout:               5 * time.Minute,
		TCPModerateReceiveBuffer: true,
	})
	engine.Start()
	return nil
}

func stopTunFD() {
	androidTunMu.Lock()
	defer androidTunMu.Unlock()
	engine.Stop()
}
