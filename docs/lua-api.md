Lua Plugin API Interface
------------------------

This is the documentation for the lua functionality interface.

# New functionality:

### FILE
- FILE.read(string directory, string filename)

### UBUS
- UBUS.call(string object_id, string method_name, table args)

### UCI
- UCI.configs()
- UCI.get(string config)
- UCI.set(string config, table modified_config)
- UCI.add(string config, bool exist_ok, table new_config)
- UCI.commit(string config, bool overwrite)
- UCI.delete(string config, table deleted_config)

### EXEC
- EXEC.run(string executable_path, table args)

### HASH
- HASH.md5(string input)
- HASH.sha1(string input)
- HASH.sha256(string input)

### HMAC
- HMAC.sha1(string key, string message)
- HMAC.sha256(string key, string message)

# Existing/Legacy functionality:

### CORE
- CORE.forkshell (WARNING: Unsafe)
- CORE.deferredshell (WARNING: Unsafe)
- CORE.lock
- CORE.unlock
- CORE.b64_encode
- CORE.__interrupt

### JSON
- JSON.parse(string json)

### SESSION
- SESSION.access(string scope, string object, string method, string permission)
- SESSION.get()

### fs
- fs.writeFragment(string filename, int seek, int length, string base64_data)