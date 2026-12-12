JSON-RPC Over Websocket Server - neo-orangerpcd
--------------------------

neo-orangerpcd is a ucode and lua scriptable and multithreaded JSON-RPC over websocket server made for OpenWrt.
neo-orangerpcd is a rewrite of mkschreder/orangerpcd.


Building
--------
```shell
mkdir build && cd build
cmake -DCMAKE_TOOLCHAIN_FILE=<toolchain file> -DCMAKE_BUILD_TYPE=Release .. 
make
```

Core RPC API
------------

OrangeRPCD implements JSON RPC protocol as it is commonly defined. The protocol
thus supports four types of messages: 

	CALL:   {"jsonrpc":"2.0","id":1,"method":"...","params":[...]}
	RESULT: {"jsonrpc":"2.0","id":1,"result":{...}}
	ERROR:  {"jsonrpc":"2.0","id":1,"error":"..."}
	EVENT:  {"jsonrpc":"2.0","method":"...","params":[...]}

Core RPC Methods
----------------

The top level RPC object is used for basic operations such as authentication,
listing available objects and calling application methods. Most of these are
implemented directly by the server.  

### challenge and login moved to [docs/authentication.md](docs/authentication.md).

### call

Method for calling an object method. Permissions are automatically enforced by
the server. Application method may impose additional permission checks. 

Only tables are supported as arguments to a method.  

FORMAT: 

	"method":"call","params":[sid,object,method,{...}]

RESULT: 

On success, shall return JSON-RPC result object with same id as request and
result field set to the value returned by the application script. 

On failure, shall return JSON-RPC error object specifying error that occured. 

### list

Lists all available objects and their methods. Can only be executed after
authenticating with the server. Optionally takes a pattern to match objects to list.
Supports multiple wildcards (`*`).

On success this method returns a table of all objects, their methods and
parameters for each method. 

FORMAT: 

	"method":"list","params":[sid,path]

RESULT: 

	"result":{"object":{"method":[args..]},...}

Example:

```json
Sending: {"jsonrpc": "2.0", "method": "list", "params": ["62599f5caeca2f7c20751010040886e3891074050d288ccfe41f9b47905c9e6c", "/iw*"], "id": 3}
Received: {"jsonrpc":"2.0","id":3,"result":{"/iwinfo":{"freqlist":[],"info":[],"txpowerlist":[],"scan":[],"survey":[],"phyname":[],"assoclist":[],"devices":[],"countrylist":[]}}}
```

Base RPC Methods
--------------

### See [docs/base-api.md](docs/base-api.md)

ucode Scripting (Recommended)
--------------

### See [docs/ucode-scripting.md](docs/ucode-scripting.md)

Lua Scripting
--------------

### See [docs/lua-c-api.md](docs/lua-c-api.md)

Access Control
--------------

orangerpcd implements scope based access control. The idea is that you application
defines an access list of essential function that it requires access to. For
example: 
	
	ubus /juci/network clients x 
	uci network * rw

	// FORMAT: scope object method permission

Each application creates a list like that. Users are then granted access to a
list of applications and a list of capabilities. Access lists contain essential
permissions for proper functioning of application - just like permissions on
android. However, the capability lists are dynamic and a user can for example
have access to "system setpassword" but not have capability
"can-set-password-other-user" which would result in user only being able to
change his own password. 

Copying
-------

This software is distributed under GPLv3 license (see COPYING file) together
with additional permissions specified in the LICENSE file as authorized by
copyright holders below: 

Copyright (c) 2026 Riley J. Theriault <rileyjtheriault@gmail.com>

Copyright (c) 2016 Martin K. Schröder <mkschreder.uk@gmail.com>

This program is free software: you can redistribute it and/or modify it under
the terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later
version. 

This program is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE.  See the GNU General Public License for more details.
			
