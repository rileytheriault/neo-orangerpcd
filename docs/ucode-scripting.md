# ucode Plugin Documentation
ucode plugins for orangerpcd are loaded from /usr/share/orange/plugin.d by default. Plugins must have 0700 permissions set or they will not be loaded.

## Defining RPC methods
ucode plugins for orangerpcd are expected to return an object to export RPC methods. Functions are passed the arguments object from the JSON-RPC call request if it matches the policy.

### Example
```ucode
function api_function_a(args) {
    ...
}

function api_function_b(args) {
    let str = args.str; // string
    let num = args.num; // integer
    let obj = args.obj; // object
    let opt_str = args.opt_str; // string or null
    ...
}

return {
    api_function_a: {
        call: api_function_a,
        policy: { }
    },
    api_function_b: {
        call: api_function_b,
        policy: { 
            str: "s", 
            num: "i",
            obj: "o",
            opt_str: "s?"
        }
    }
}
```
## Accepted Policy Types (case-insensitive)
- string - "s"
- integer - "i"
- double - "d"
- boolean - "b"
- array - "a"
- object - "o"

Appending `?` to the type string makes the argument optional.

## Policy Mismatch Errors

If the request arguments do not match the method policy, the method will not be called and an error will be returned.
If the user has the `orange debug * r` acl, they will be sent a detailed error message. Otherwise, they will be sent a generic error message.

Example output:
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/example", "api_function_a", {"not_in_policy": true}], "id": 36}
Received: {"jsonrpc":"2.0","id":36,"error":{"str":"ucode RPC Error:\n    Argument 'not_in_policy' not found in policy for method api_function_a from object /example.\n        Expected: api_function_a { }\n        Got: api_function_a { not_in_policy: boolean }\n","code":-32602}}
```
```
ucode RPC Error:
    Argument 'not_in_policy' not found in policy for method api_function_a from object /example.
        Expected: api_function_a { }
        Got: api_function_a { not_in_policy: boolean }
```
```json
Sending: {"jsonrpc": "2.0", "method": "call", "params": ["<session ID>", "/example", "api_function_b", {"str": "hi", "num": ":3", "obj": {}}], "id": 37}
Received: {"jsonrpc":"2.0","id":37,"error":{"str":"ucode RPC Error:\n    Type of parameter 'num' to method api_function_b from object /example does not match expected type.\n        Expected: api_function_b { str: string, num: integer, obj: object, opt_str?: string }\n        Got: api_function_b { str: string, num: string, obj: object }","code":-32602}}
```
```
ucode RPC Error:
    Type of parameter 'num' to method api_function_b from object /example does not match expected type.
        Expected: api_function_b { str: string, num: integer, obj: object, opt_str?: string }
        Got: api_function_b { str: string, num: string, obj: object }
```

## C API
Plugins loaded by orangerpcd can call various global C functions in addition to the base functione defined by ucode.

### IWINFO
- array IWINFO.devices()
- object IWINFO.info(string ifname)
- array IWINFO.scan(string ifname)
- array IWINFO.assoclist(string ifname)
- object IWINFO.assoclist(string ifname, string mac)
- array IWINFO.freqlist(string ifname)
- array IWINFO.txpowerlist(string ifname)
- array IWINFO.countrylist(string ifname)
- array IWINFO.survey(string ifname)
- string IWINFO.phyname(string section)

See [base-api.md](base-api.md) for result structures.

### UCI
- object UCI.configs()
- object UCI.get(string config)
- bool UCI.set(string config, object modifications)
- bool UCI.add(string config, bool exist_ok, object modifications)
- bool UCI.commit(string config, bool overwrite)
- bool UCI.delete(string config, object deleted_config)

See [base-api.md](base-api.md) for parameter structures.

### UBUS
- object UBUS.call(string object_id, string method_name, object args)

### EXEC
- (int status, string stdout, string stderr) EXEC.run(string path, object args)

### JSON
- string JSON.encode((object | array) in)
- any JSON.decode(string json)

### SESSION
- object SESSION.get()
- boolean SESSION.access(string scope, string object, string method, string permissions)

### SYSTEM
- bool SYSTEM.reboot()

### HASH
- string HASH.md5(string input)
- string HASH.sha1(string input)
- string HASH.sha256(string input)

### HMAC
- string HMAC.sha1(string key, string message)
- string HMAC.sha256(string key, string message)

### CRNG
- string CRNG.alphanum(integer length)
- integer CRNG.int()
- string CRNG.hex(integer length)

### BASE32
- string BASE32.encode(string input)
- string BASE32.decode(string base32)

### BASE64
- string BASE64.encode(string input)
- string BASE64.decode(string base64)

## C API Parameter Errors

If a plugin passes invalid parameters to a C API function, an exception will be raised.

Examples:
```
[12-12-2026 00:59:02.501] [orange_ucexception.c:253] [ERROR] orange_ucexception_get_stacktrace: Type Exception: ucode C API Error:
    Required argument #1 to API function UCI.add() missing.
        Expected: UCI.add(string config, boolean exist_ok, object values)
        Got: UCI.add()

When calling method test_too_few_param from object /ucode, loaded from plugin: /usr/lib/orange/api/ucode.uc

Stacktrace:
    #0 in function <anonymous>() at /usr/lib/orange/api/ucode.uc:75
```
```
[12-12-2026 00:59:02.502] [orange_ucexception.c:253] [ERROR] orange_ucexception_get_stacktrace: Type Exception: ucode C API Error:
    Expected string for argument #1 to API function UCI.add(). Got integer.
        Expected: UCI.add(string config, boolean exist_ok, object values)
        Got: UCI.add(integer, integer, integer)

When calling method test_invalid_param from object /ucode, loaded from plugin: /usr/lib/orange/api/ucode.uc

Stacktrace:
    #0 in function <anonymous>() at /usr/lib/orange/api/ucode.uc:79
```

## Exception Handling and Debugging

When a ucode plugin throws an exception that isn't caught, a full stacktrace will be logged.

### Example
/usr/lib/orange/api/ucode.uc:
```ucode
function yet_another_function() {
    die("Error test!");
    return 0;
}

function other_function() {
    yet_another_function();
    return 0;
}

function test() {
    other_function();
    return { success: true };
}

return {
    test: {
	    call: test,
	    policy: { }
	}
}
```
In this example, when a call request is sent to /ucode test, an error will be logged:
```
[11-12-2026 22:04:41.991] [orange_ucexception.c:253] [ERROR] orange_ucexception_get_stacktrace: Implementation Exception: Error test!
When calling method test from object /ucode, loaded from plugin: /usr/lib/orange/api/ucode.uc

Stacktrace:
    #0 in function yet_another_function() at /usr/lib/orange/api/ucode.uc:2
    #1 in function other_function() at /usr/lib/orange/api/ucode.uc:7
    #2 in function <anonymous>() at /usr/lib/orange/api/ucode.uc:12
```
If the user has the `orange debug * r` acl, they will be sent back the full stacktrace:
```json
{
  "jsonrpc": "2.0",
  "id": 33,
  "error": {
    "str": "Implementation Exception: Error test!\nWhen calling method test from object /ucode, loaded from plugin: /usr/lib/orange/api/ucode.uc\n\nStacktrace:\n    #0 in function yet_another_function() at /usr/lib/orange/api/ucode.uc:2\n    #1 in function other_function() at /usr/lib/orange/api/ucode.uc:7\n    #2 in function <anonymous>() at /usr/lib/orange/api/ucode.uc:12",
    "code": -32603
  }
}
```
Otherwise, they will be sent a generic error:
```json
{
  "jsonrpc": "2.0",
  "id": 33,
  "error": {
    "str": "Internal server error!",
    "code": -32603
  }
}
```