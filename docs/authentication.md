neo-orangerpcd Authentication Documentation
------------------------

1. Send a challenge request
- CLIENT -> SERVER: `{"jsonrpc": "2.0", "id": 1, "method": "challenge", "params": ["username"]}`
- SERVER -> CLIENT: `{"jsonrpc": "2.0", "id": 1, "result": {"token": "d600d90d64b7e06c8bed8488d30a3671933962d977e5213bce25b14f3a90e7a1", "salt": "3qu8vwt7o8gI50Br", "hash_type":"sha256crypt"}}`


- result["token"] is the server challenge.
- result["salt"] is the UNIX account salt.
- result["hash_type"] is the UNIX hash type.

2. Compute challenge response and send a login request
```
let username = <username>;
let password = <plaintext password>;
let user = <user from UCI config>;

let server_challenge = challenge_result["token"];
let salt = challenge_result["salt"];
let hash_type = challenge_result["hash_type];

if (hash_type == "md5crypt") {
    let hash = md5crypt(password, salt);
} else if (hash_type == "sha256crypt") {
    let hash = sha256crypt(password, salt);
} else if (hash_type == "sha512crypt") {
    let hash = sha512crypt(password, salt);
}

let challenge_response = HMAC-SHA-256(key=hash, message=server_challenge);
let client_challenge = random_string(bytes=32);

let request_parameters = [username, challenge_response, client_challenge];

if (user.totp_enabled) {
    let totp = TOTP-HMAC-SHA-1(secret=user.totp_secret, time_step=user.totp_time_step, digits=6);
    let totp_response = HMAC-SHA-256(key=totp, message=server_challenge);
    
    request_parameters.append(totp_response);
}

websocket.send(JSON.encode({"jsonrpc": "2.0", "id": 2, "method": "login", "params": request_parameters}));
```

- CLIENT -> SERVER: `{"jsonrpc": "2.0", "id": 2, "method": "login", "params": ["username", "a03ed148d5a6dd8c4dd28ad6c26f0897cff8d551a2503ede3132e2652dc2ec6b", "cYHQTGzWH74VqoUWtHgeJ7nOZec74uXy", "af80530f511602408142871ac0be891be2d697e39cf7a442dde7045bf741adf6"]}`
- SERVER -> CLIENT: `{"jsonrpc": "2.0", "id": 2, "result": {"success": "9cf68645b2163f09a62af01e2a24b28c17f35011419b117b9101faa3aec6a135", "server_response": "8c2970346786b7163eab0129edde5205d8e3299633f8fe151f8466f526804a02"}}`


- result["success"] is the session ID.
- result["server_response"] is the server response.

3. Validate server response

```
let server_response = login_result["server_response"];
let expected_server_response = HMAC-SHA-256(key=hash, message=client_challenge);
if (server_response != expected_server_response) {
    ERROR("Server response does not match expected server response!");
}
```

4. Call methods with session ID

```
let session_id = login_result["success"];
websocket.send(JSON.encode({"jsonrpc": "2.0", "id": 3, "method": "call", "params": [session_id, "/uci", "get", {"config": "orange"}]}))
```