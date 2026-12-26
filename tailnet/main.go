package main

import (
	"context"
	"encoding/json"
	"fmt"
	"log"
	"net/http"
	"net/http/httputil"
	"net/netip"
	"net/url"
	"os"
	"os/signal"
	"path/filepath"
	"strings"
	"syscall"
	"time"

	"tailscale.com/client/local"
	"tailscale.com/ipn/ipnstate"
	"tailscale.com/tsnet"
)

const (
	webApp       = "http://127.0.0.1:80"
	tailnetPort  = ":80"
	statusPeriod = 2 * time.Second
	logoutLimit  = 15 * time.Second
	headerLimit  = 10 * time.Second
)

type status struct {
	State   string `json:"state"`
	Login   string `json:"login_url,omitempty"`
	Account string `json:"account,omitempty"`
	Name    string `json:"name,omitempty"`
	Address string `json:"address,omitempty"`
	Home    string `json:"home_address,omitempty"`
}

func main() {
	if len(os.Args) != 4 {
		fmt.Fprintln(os.Stderr, "usage: freetvbox-tailnet <state-folder> <status-file> <name>")
		os.Exit(2)
	}
	stateFolder, statusFile, name := os.Args[1], os.Args[2], os.Args[3]
	server := &tsnet.Server{Hostname: name, Dir: stateFolder, Logf: func(string, ...any) {}}
	writeStatus(statusFile, status{State: "starting"})
	if err := server.Start(); err != nil {
		log.Fatal(err)
	}
	client, err := server.LocalClient()
	if err != nil {
		log.Fatal(err)
	}
	go serveWebApp(server)
	go reportStatus(client, statusFile)
	finish(server, client, statusFile, waitForSignal())
}

func serveWebApp(server *tsnet.Server) {
	listener, err := server.Listen("tcp", tailnetPort)
	if err != nil {
		log.Fatal(err)
	}
	target, _ := url.Parse(webApp)
	log.Fatal(webAppServer(webAppProxy(target)).Serve(listener))
}

func webAppServer(handler http.Handler) *http.Server {
	server := &http.Server{Handler: handler, ReadHeaderTimeout: headerLimit}
	server.SetKeepAlivesEnabled(false)
	return server
}

func webAppProxy(target *url.URL) *httputil.ReverseProxy {
	proxy := httputil.NewSingleHostReverseProxy(target)
	proxy.FlushInterval = -1
	return proxy
}

func reportStatus(client *local.Client, statusFile string) {
	last := status{}
	for {
		current := readStatus(client)
		if current != last {
			writeStatus(statusFile, current)
			last = current
		}
		time.Sleep(statusPeriod)
	}
}

func readStatus(client *local.Client) status {
	ctx, cancel := context.WithTimeout(context.Background(), statusPeriod)
	defer cancel()
	tailnet, err := client.StatusWithoutPeers(ctx)
	if err != nil {
		return status{State: "starting"}
	}
	return statusFrom(tailnet)
}

func statusFrom(tailnet *ipnstate.Status) status {
	switch tailnet.BackendState {
	case "NeedsLogin", "NeedsMachineAuth":
		return status{State: "needs-login", Login: tailnet.AuthURL}
	case "Running":
		return runningStatus(tailnet)
	default:
		return status{State: "starting"}
	}
}

func runningStatus(tailnet *ipnstate.Status) status {
	running := status{State: "running"}
	if tailnet.Self == nil {
		return running
	}
	running.Name = strings.SplitN(tailnet.Self.DNSName, ".", 2)[0]
	if len(tailnet.Self.TailscaleIPs) > 0 {
		running.Address = tailnet.Self.TailscaleIPs[0].String()
	}
	running.Home = publicFour(tailnet.Self.Addrs)
	if user, ok := tailnet.User[tailnet.Self.UserID]; ok {
		running.Account = user.LoginName
	}
	return running
}

func publicFour(endpoints []string) string {
	sharedByCarrier := netip.MustParsePrefix("100.64.0.0/10")
	for _, endpoint := range endpoints {
		at, err := netip.ParseAddrPort(endpoint)
		if err != nil {
			continue
		}
		host := at.Addr().Unmap()
		public := host.Is4() && host.IsGlobalUnicast() && !host.IsPrivate()
		if public && !sharedByCarrier.Contains(host) {
			return host.String()
		}
	}
	return ""
}

func writeStatus(statusFile string, current status) {
	text, _ := json.Marshal(current)
	temporary := filepath.Join(filepath.Dir(statusFile), ".status.json.new")
	if err := os.WriteFile(temporary, append(text, '\n'), 0644); err != nil {
		log.Print(err)
		return
	}
	if err := os.Rename(temporary, statusFile); err != nil {
		log.Print(err)
	}
}

func waitForSignal() os.Signal {
	signals := make(chan os.Signal, 1)
	signal.Notify(signals, syscall.SIGTERM, syscall.SIGINT, syscall.SIGUSR1)
	return <-signals
}

func finish(server *tsnet.Server, client *local.Client, statusFile string, received os.Signal) {
	if received == syscall.SIGUSR1 {
		ctx, cancel := context.WithTimeout(context.Background(), logoutLimit)
		if err := client.Logout(ctx); err != nil {
			log.Print(err)
		}
		cancel()
	}
	server.Close()
	os.Remove(statusFile)
}
