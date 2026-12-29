package main

import (
	"fmt"
	"os"
	"os/exec"
	"strconv"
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
	logFile, _ := os.CreateTemp("", "vshvpn-tun-*.log")
	cmd := exec.Command(exe, "--tun-proxy", "--fd", strconv.Itoa(fd), "--socks", strconv.Itoa(socksPort))
	if logFile != nil {
		cmd.Stdout = logFile
		cmd.Stderr = logFile
	} else {
		cmd.Stdout = os.Stderr
		cmd.Stderr = os.Stderr
	}
	if err := cmd.Start(); err != nil {
		if logFile != nil {
			_ = logFile.Close()
			_ = os.Remove(logFile.Name())
		}
		return err
	}
	androidTunCmd = cmd
	go func() {
		_ = cmd.Wait()
		if logFile != nil {
			_ = logFile.Close()
		}
	}()
	time.Sleep(500 * time.Millisecond)
	if cmd.ProcessState != nil && cmd.ProcessState.Exited() {
		msg := ""
		if logFile != nil {
			b, _ := os.ReadFile(logFile.Name())
			msg = string(b)
			_ = os.Remove(logFile.Name())
		}
		if len(msg) > 300 {
			msg = msg[len(msg)-300:]
		}
		if msg != "" {
			return fmt.Errorf("tun proxy exited: %s", msg)
		}
		return fmt.Errorf("tun proxy exited")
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
