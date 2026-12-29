package main

import (
	"fmt"
	"os"
	"os/exec"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/xjasonlyu/tun2socks/v2/engine"
)

var androidTunMu sync.Mutex
var androidTunCmd *exec.Cmd

func runTunProxy(fd, socksPort int) {
	engine.Insert(&engine.Key{
		MTU:                      1500,
		Proxy:                    fmt.Sprintf("socks5://127.0.0.1:%d", socksPort),
		Device:                   fmt.Sprintf("fd://%d", fd),
		LogLevel:                 "error",
		UDPTimeout:               5 * time.Minute,
		TCPModerateReceiveBuffer: true,
	})
	engine.Start()
	select {}
}

func startTunFD(socksPort, fd int) error {
	androidTunMu.Lock()
	defer androidTunMu.Unlock()
	stopTunFDLocked()
	exe, err := os.Executable()
	if err != nil {
		return err
	}
	logPath := fmt.Sprintf("%s/vshvpn-tun-%d.log", os.TempDir(), time.Now().UnixNano())
	logFile, _ := os.OpenFile(logPath, os.O_CREATE|os.O_WRONLY|os.O_TRUNC, 0600)
	cmd := exec.Command(exe, "--tun-proxy", "--fd", strconv.Itoa(fd), "--socks", strconv.Itoa(socksPort))
	if logFile != nil {
		cmd.Stdout = logFile
		cmd.Stderr = logFile
	}
	if err := cmd.Start(); err != nil {
		if logFile != nil {
			_ = logFile.Close()
			_ = os.Remove(logPath)
		}
		return err
	}
	androidTunCmd = cmd
	done := make(chan error, 1)
	go func() { done <- cmd.Wait() }()
	select {
	case waitErr := <-done:
		if logFile != nil {
			_ = logFile.Close()
		}
		b, _ := os.ReadFile(logPath)
		msg := strings.TrimSpace(string(b))
		_ = os.Remove(logPath)
		if len(msg) > 400 {
			msg = msg[len(msg)-400:]
		}
		if msg != "" {
			return fmt.Errorf("tun proxy exited: %s", msg)
		}
		if waitErr != nil {
			return fmt.Errorf("tun proxy exited: %v", waitErr)
		}
		return fmt.Errorf("tun proxy exited")
	case <-time.After(700 * time.Millisecond):
		if logFile != nil {
			_ = logFile.Close()
		}
	}
	return nil
}

func stopTunFD() {
	androidTunMu.Lock()
	defer androidTunMu.Unlock()
	stopTunFDLocked()
}

func stopTunFDLocked() {
	if androidTunCmd != nil && androidTunCmd.Process != nil {
		_ = androidTunCmd.Process.Kill()
		_, _ = androidTunCmd.Process.Wait()
	}
	androidTunCmd = nil
}
