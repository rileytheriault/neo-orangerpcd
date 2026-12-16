# orangerpcd RPC Base Implementation

This is the documentation for the base RPC object implementations, which are written in C and can be found [here](../src/rpc/impl).

## Implemented base objects
- [/iwinfo](#iwinfo)
  - [/iwinfo devices](#iwinfo-devices)
  - [/iwinfo info](#iwinfo-info)
  - [/iwinfo scen](#iwinfo-scan)
  - [/iwinfo assoclist](#iwinfo-assoclist)
  - [/iwinfo freqlist](#iwinfo-freqlist)
  - [/iwinfo txpowerlist](#iwinfo-txpowerlist)
  - [/iwinfo countrylist](#iwinfo-countrylist)
  - [/iwinfo survey](#iwinfo-survey)
- [/uci](#uci)
  - [/uci configs](#uci-configs)
  - [/uci get](#uci-get)
  - [/uci set](#uci-set)
  - [/uci add](#uci-add)
  - [/uci delete](#uci-delete)
  - [/uci commit](#uci-commit)
- [/orange](#orange)
  - [/orange add_totp](#orange-add_totp)
  - [/orange remove_totp](#orange-remove_totp)
  - [/orange generate_totp_secret](#orange-generate_totp_secret)
  - [/orange build_info](#orange-build_info)
- [/system](#system)
  - [/system reboot](#system-reboot)
- [/juci/ping](#juci-ping)
  - [/juci/ping send](#juci-ping-send)

## /iwinfo

### /iwinfo devices
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "devices", {}], "id": 9}
Received: {"jsonrpc":"2.0","id":9,"result":{"values":["wlan0"]}}
```

Request arguments format:
```json
{}
```

Result format:
```json
{
  "values": [<array of strings>]
}
```

### /iwinfo info
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "info", {"ifname": "wlan0"}], "id": 16}
Received: {"jsonrpc":"2.0","id":16,"result":{"phy":"phy0","bssid":"02:00:00:00:00:00","country":"00","mode":"Client","txpower":20,"quality_max":70,"htmodes":["HT20","HT40","VHT20","VHT40","VHT80","VHT80+80","VHT160","HE20","HE40","HE80","HE80+80","HE160","EHT20","EHT40","EHT80","EHT80+80","EHT160","EHT320"],"hwmodes":["b","g","n","ac","ax","be"],"hwmodes_text":"ac/ax/b/be/g/n","htmode":"NOHT","hwmode":"n","hardware":{}}}
```

Request arguments format:
```json
{
  "ifname": <string>
}
```

Result format:
```json
{
  "phy": <string>,
  "ssid": <string>,
  "bssid": <string>,
  "country": <string>,
  "frequency": <integer>,
  "frequency_offset": <integer>,
  "mode": <string>,
  "channel": <integer>,
  "center_chan1": <integer>,
  "center_chan2": <integer>,
  "txpower": <integer>,
  "txpower_offset": <integer>,
  "quality": <integer>,
  "quality_max": <integer>,
  "signal": <integer>,
  "noise": <integer>,
  "bitrate": <integer>,
  "encryption": {
    "enabled": <boolean>,
    "wpa": [<array of integers: 1, 2, 3>],
    "authentication": [<array of strings>],
    "wep": [<array of strings>],
    "ciphers": [<array of strings>]
  },
  "htmodes": [<array of strings>],
  "hwmodes": [<array of strings>],
  "hwmodes_text": <string>,
  "htmode": <string>,
  "hwmode": <string>,
  "hardware": {
    "ids": [<vendor_id>, <device_id>, <subsystem_vendor_id>, <subsystem_device_id>]
  }
}
```

### /iwinfo scan
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "scan", {"ifname": "wlan0"}], "id": 17}
Received: {"jsonrpc":"2.0","id":17,"result":{"results":[{"bssid":"02:00:00:00:01:00","ssid":"ExampleAP","moode":"Master","band":2,"channel":6,"mhz":2437,"signal":-45,"quality":60,"quality_max":70,"ht_operation":{"primary_channel":6,"secondary_channel_offset":"above","channel_width":40},"encryption":{"enabled":true,"wpa":[2],"authentication":["psk"],"ciphers":["ccmp"]}}]}}
```

Request arguments format:
```json
{
  "ifname": <string>
}
```

Result format:
```json
{
  "results": [
    {
      "bssid": <string>,
      "ssid": <string>,
      "moode": <string>,
      "band": <integer>,
      "channel": <integer>,
      "mhz": <integer>,
      "signal": <integer>,
      "quality": <integer>,
      "quality_max": <integer>,
      "ht_operation": {
        "primary_channel": <integer>,
        "secondary_channel_offset": <string>,
        "channel_width": <integer>
      },
      "vht_operation": {
        "channel_width": <integer>,
        "center_freq_1": <integer>,
        "center_freq_2": <integer>
      },
      "he_operation": {
        "channel_width": <integer>,
        "center_freq_1": <integer>,
        "center_freq_2": <integer>
      },
      "eht_operation": {
        "channel_width": <integer>,
        "center_freq_1": <integer>,
        "center_freq_2": <integer>
      },
      "encryption": {
        "enabled": <boolean>,
        "wpa": [<array of integers: 1, 2, 3>],
        "authentication": [<array of strings>],
        "wep": [<array of strings>],
        "ciphers": [<array of strings>]
      }
    },
    ...
  ]
}
```

### /iwinfo assoclist
Example (all associated stations):
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "assoclist", {"ifname": "wlan0"}], "id": 18}
Received: {"jsonrpc":"2.0","id":18,"result":{"results":[{"mac":"02:00:00:00:02:00","signal":215,"signal_avg":215,"noise":-95,"inactive":120,"connected_time":3600,"thr":0,"authorized":true,"authenticated":true,"preamble":"long","wme":true,"mfp":false,"tdls":false,"llid":0,"plid":0,"plink_state":"","local_ps":"","peer_ps":"","nonpeer_ps":"","rx":{"drop_misc":0,"bytes":10240,"packets":128,"ht":false,"vht":false,"he":true,"eht":false,"mhz":2437,"rate":143400,"mcs":11,"nss":1,"he_gi":0,"he_dcm":0},"tx":{"failed":0,"retries":0,"packets":64,"bytes":8192,"ht":false,"vht":false,"he":true,"eht":false,"mhz":2437,"rate":143400,"mcs":11,"nss":1,"he_gi":0,"he_dcm":0}}]}}
```
Example (filtered by station `mac`):
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "assoclist", {"ifname": "wlan0", "mac": "02:00:00:00:02:00"}], "id": 19}
Received: {"jsonrpc":"2.0","id":19,"result":{"mac":"02:00:00:00:02:00","signal":215,"signal_avg":215,"noise":-95,"inactive":120,"connected_time":3600,"thr":0,"authorized":true,"authenticated":true,"preamble":"long","wme":true,"mfp":false,"tdls":false,"llid":0,"plid":0,"plink_state":"","local_ps":"","peer_ps":"","nonpeer_ps":"","rx":{"drop_misc":0,"bytes":10240,"packets":128,"ht":false,"vht":false,"he":true,"eht":false,"mhz":2437,"rate":143400,"mcs":11,"nss":1,"he_gi":0,"he_dcm":0},"tx":{"failed":0,"retries":0,"packets":64,"bytes":8192,"ht":false,"vht":false,"he":true,"eht":false,"mhz":2437,"rate":143400,"mcs":11,"nss":1,"he_gi":0,"he_dcm":0}}}
```

Request arguments format (all associated stations):
```json
{
  "ifname": <string>
}
```

Request arguments format (filtered by station `mac`):
```json
{
  "ifname": <string>,
  "mac": <string>
}
```

Result format (when `mac` is omitted or invalid):
```json
{
  "results": [
    {
      "mac": <string or null>,
      "signal": <integer>,
      "signal_avg": <integer>,
      "noise": <integer>,
      "inactive": <integer>,
      "connected_time": <integer>,
      "thr": <integer>,
      "authorized": <boolean>,
      "authenticated": <boolean>,
      "preamble": <string>,
      "wme": <boolean>,
      "mfp": <boolean>,
      "tdls": <boolean>,
      "llid": <integer>,
      "plid": <integer>,
      "plink_state": <string>,
      "local_ps": <string>,
      "peer_ps": <string>,
      "nonpeer_ps": <string>,
      "rx": {
        "drop_misc": <integer>,
        "bytes": <integer>,
        "packets": <integer>,
        "ht": <boolean>,
        "vht": <boolean>,
        "he": <boolean>,
        "eht": <boolean>,
        "mhz": <integer>,
        "rate": <integer>,
        "mcs": <integer>,
        "40mhz": <boolean>,
        "short_gi": <boolean>,
        "nss": <integer>,
        "he_gi": <integer>,
        "he_dcm": <integer>,
        "eht_gi": <integer>
      },
      "tx": {
        "failed": <integer>,
        "retries": <integer>,
        "packets": <integer>,
        "bytes": <integer>,
        "ht": <boolean>,
        "vht": <boolean>,
        "he": <boolean>,
        "eht": <boolean>,
        "mhz": <integer>,
        "rate": <integer>,
        "mcs": <integer>,
        "40mhz": <boolean>,
        "short_gi": <boolean>,
        "nss": <integer>,
        "he_gi": <integer>,
        "he_dcm": <integer>,
        "eht_gi": <integer>
      }
    },
    ...
  ]
}
```

Result format (when a valid `mac` is provided and matched):
```json
{
  "mac": <string or null>,
  "signal": <integer>,
  "signal_avg": <integer>,
  "noise": <integer>,
  "inactive": <integer>,
  "connected_time": <integer>,
  "thr": <integer>,
  "authorized": <boolean>,
  "authenticated": <boolean>,
  "preamble": <string>,
  "wme": <boolean>,
  "mfp": <boolean>,
  "tdls": <boolean>,
  "llid": <integer>,
  "plid": <integer>,
  "plink_state": <string>,
  "local_ps": <string>,
  "peer_ps": <string>,
  "nonpeer_ps": <string>,
  "rx": {
    "drop_misc": <integer>,
    "bytes": <integer>,
    "packets": <integer>,
    "ht": <boolean>,
    "vht": <boolean>,
    "he": <boolean>,
    "eht": <boolean>,
    "mhz": <integer>,
    "rate": <integer>,
    "mcs": <integer>,
    "40mhz": <boolean>,
    "short_gi": <boolean>,
    "nss": <integer>,
    "he_gi": <integer>,
    "he_dcm": <integer>,
    "eht_gi": <integer>
  },
  "tx": {
    "failed": <integer>,
    "retries": <integer>,
    "packets": <integer>,
    "bytes": <integer>,
    "ht": <boolean>,
    "vht": <boolean>,
    "he": <boolean>,
    "eht": <boolean>,
    "mhz": <integer>,
    "rate": <integer>,
    "mcs": <integer>,
    "40mhz": <boolean>,
    "short_gi": <boolean>,
    "nss": <integer>,
    "he_gi": <integer>,
    "he_dcm": <integer>,
    "eht_gi": <integer>
  }
}
```

### /iwinfo freqlist
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "freqlist", {"ifname": "wlan0"}], "id": 20}
Received: {"jsonrpc":"2.0","id":20,"result":{"results":[{"band":2,"channel":1,"mhz":2412,"restricted":false,"flags":[],"active":true},{"band":2,"channel":6,"mhz":2437,"restricted":false,"flags":[],"active":false}]}}
```

Request arguments format:
```json
{
  "ifname": <string>
}
```

Result format:
```json
{
  "results": [
    {
      "band": <integer>,
      "channel": <integer>,
      "mhz": <integer>,
      "restricted": <boolean>,
      "flags": [<array of strings>],
      "active": <boolean>
    },
    ...
  ]
}
```

### /iwinfo txpowerlist
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "txpowerlist", {"ifname": "wlan0"}], "id": 21}
Received: {"jsonrpc":"2.0","id":21,"result":{"results":[{"dbm":20,"mw":100,"active":true}]}}
```

Request arguments format:
```json
{
  "ifname": <string>
}
```

Result format:
```json
{
  "results": [
    {
      "dbm": <integer>,
      "mw": <integer>,
      "active": <boolean>
    },
    ...
  ]
}
```

### /iwinfo countrylist
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "countrylist", {"ifname": "wlan0"}], "id": 22}
Received: {"jsonrpc":"2.0","id":22,"result":{"results":[{"code":"00","country":"World","iso3166":"00","active":true},{"code":"US","country":"United States","iso3166":"US","active":false}]}}
```

Request arguments format:
```json
{
  "ifname": <string>
}
```

Result format:
```json
{
  "results": [
    {
      "code": <string>,
      "country": <string>,
      "iso3166": <string>,
      "active": <boolean>
    },
    ...
  ]
}
```

### /iwinfo survey
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/iwinfo", "survey", {"ifname": "wlan0"}], "id": 23}
Received: {"jsonrpc":"2.0","id":23,"result":{"results":[{"mhz":2412,"noise":161,"active_time":12500,"busy_time":1200,"busy_time_ext":0,"rx_time":800,"tx_time":400}]}}
```

Request arguments format:
```json
{
  "ifname": <string>
}
```

Result format:
```json
{
  "results": [
    {
      "mhz": <integer>,
      "noise": <integer>,
      "active_time": <integer>,
      "busy_time": <integer>,
      "busy_time_ext": <integer>,
      "rx_time": <integer>,
      "tx_time": <integer>
    },
    ...
  ]
}
```

### /iwinfo phyname
Request arguments format:
```json
{
  "section": <string>
}
```

Result format:
```json
{
  "phyname": <string>
}
```

## /uci

### /uci configs
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["dd191d881f2814d09e18d5a5ff7a80215904f71dcefc3b2679f4926f89539108", "/uci", "configs", {}], "id": 9}
Received: {"jsonrpc":"2.0","id":9,"result":{"configs":["dhcp","dropbear","firewall","juci","network","orange","rpcd","system","wireless"]}}
```

Request arguments format:
```json
{}
```

Result format:
```json
{
  "configs": [<array of strings>]
}
```

### /uci get
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/uci", "get", {"config": "orange"}], "id": 10}
Received: {"jsonrpc":"2.0","id":10,"result":{"values":{"admin":{".anonymous":false,".type":"login",".name":"admin",".index":0,"acls":["test*"]},"root":{".anonymous":false,".type":"login",".name":"root",".index":1,"acls":["test*","juci*"]}}}}
```

Request arguments format:
```json
{
  "config": <string>
}
```

Result format:
```json
{
  "values": {
    "<section name>": {
      ".anonymous": <boolean>,
      ".type": <string>,
      ".name": <string>,
      ".index": <integer>,
      "<option name>": <string> | <array of strings>,
      ...
    },
    ...
  }
}
```

### /uci set
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/uci", "set", {"config": "wireless", "values": {"default_radio0": {"ssid": "HelloWorld"}, "default_radio1": {"ssid": "HelloWorld"}}}], "id": 11}
Received: {"jsonrpc":"2.0","id":11,"result":{"success":true}}
```

Request arguments format:
```json
{
  "config": <string>,
  "values": {
    "<section name>": {
      "<option name>": <string> | <array of strings>,
      ...
    },
    ...
  }
}
```

Result format:
```json
{
  "success": <boolean>
}
```

### /uci add
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID", "/uci", "add", {"config": "orange", "exist_ok": false, "values": {"example": {"hello": "world"}}}], "id": 12}
Received: {"jsonrpc":"2.0","id":12,"result":{"success":true}}
```

Request arguments format:
```json
{
  "config": <string>,
  "exist_ok": <boolean>
  "values": {
    "<section name>": {
      "<option name>": <string> | <array of strings>,
      ...
    },
    ...
  }
}
```

Result format:
```json
{
  "success": <boolean>
}
```

### /uci delete
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/uci", "delete", {"config": "orange", "values": {"example": "*"}}], "id": 14}
Received: {"jsonrpc":"2.0","id":14,"result":{"success":true}}
```

Request arguments format:
```json
{
  "config": <string>,
  "exist_ok": <boolean>
  "values": {
    "<section name>": <array of option name strings> | <string '*' for entire section>,
    ...
  }
}
```

Result format:
```json
{
  "success": <boolean>
}
```

### /uci commit
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/uci", "commit", {"config": "orange"}], "id": 15}
Received: {"jsonrpc":"2.0","id":15,"result":{"success":true}}
```

Result format:
```json
{
  "success": <boolean>
}
```

Request arguments format:
```json
{
  "config": <string>,
  "overwrite": <boolean, default: false>
}
```

## /orange

### /orange add_totp
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", ",/orange", "add_totp", {"username": "admin", "secret": "PCDQYB4XIMAIMQPKASAE5W4N2T26KP25"}], "id": 43}
Received: {"jsonrpc":"2.0","id":43,"result":{"success":true}}
```

Request arguments format:
```json
{
  "username": <string>,
  "secret": <base32 encoded string>,
  "current_totp": <current TOTP for new secret>,
  "time_step": <integer, default: 30>
}
```

Result format:
```json
{
  "success": <boolean>
}
```

### /orange remove_totp
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/orange", "remove_totp", {"username": "admin"}], "id": 44}
Received: {"jsonrpc":"2.0","id":44,"result":{"success":true}}
```

Result format:
```json
{
  "success": <boolean>
}
```

### /orange generate_totp_secret
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["dad1f6d8f3396316f5cf3b83a3da2e577c78a29c70291e327db7e5bde56973a4", "/orange", "generate_totp_secret", {}], "id": 46}
Received: {"jsonrpc":"2.0","id":46,"result":{"secret":"2ZCNU433FEPITR4L44RNLIEXKIT2OWEB"}}
```

Result format:
```json
{
  "secret": <string>
}
```

### /orange build_info
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["4edbf403cde15c246aea662a095534057d8a5fbd17deb818b69f52ae0053423f", "/orange", "build_info", {}], "id": 48}
Received: {"jsonrpc":"2.0","id":48,"result":{"package":{"name":"neo-orangerpcd","version":"alpha-1.70","target":"OpenWrt","target_arch":"x86_64","features":{"lua":true,"ucode":true,"iwinfo":true,"ubus":true},"maintainers":[{"name":"Riley Theriault","email":"rileyjtheriault@gmail.com"}],"security_contacts":[{"name":"Riley Theriault","email":"rileyjtheriault@gmail.com"}]}}}
```

Result format:
```json
{
  "package": {
    "name": <string>,
    "version": <string>,
    "target": <string>,
    "target_arch" <string: x86_64, x86, aarch64, arm32, riscv64, riscv32, mips64, mips32, <unknown>>,
    "features": {
      "lua": <boolean>,
      "ucode": <boolean>,
      "iwinfo": <boolean>,
      "ubus": <boolean>
    },
    "maintainers": [
      {
        "name": <string>,
        "email": <string>
      },
      ...
    ],
    "security_contacts": [
      {
        "name": <string>,
        "email": <string>
      },
      ...
    ]
  }
}
```

Additional security contacts can be added in [config.h](../src/config.h)

## /system

### /system reboot
Example:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/system", "reboot", {}], "id": 16}
Received: {"jsonrpc":"2.0","id":16,"result":{"success":true}}
```

Request arguments format:
```json
{}
```

Result format:
```json
{}
```

## /juci/ping

### /juci/ping send
Useful for keeping the websocket connection alive and checking if the router is still reachable.

Request arguments format:
```json
{}
```

Result format:
```json
{
  "live": true
}
```