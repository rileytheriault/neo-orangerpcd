Lua Plugin API Interface
------------------------

This is the documentation for the lua functionality interface.

# New functionality:

### IWINFO
- array IWINFO.devices()
- table IWINFO.info(string ifname)
- array IWINFO.scan(string ifname)
- array IWINFO.assoclist(string ifname)
- table IWINFO.assoclist(string ifname, string mac)
- array IWINFO.freqlist(string ifname)
- array IWINFO.txpowerlist(string ifname)
- array IWINFO.countrylist(string ifname)
- array IWINFO.survey(string ifname)
- string IWINFO.phyname(string section)

### UCI
- table UCI.configs()
- table UCI.get(string config)
- bool UCI.set(string config, table modifications)
- bool UCI.add(string config, bool exist_ok, table modifications)
- bool UCI.commit(string config, bool overwrite)
- bool UCI.delete(string config, table deleted_config)

### UBUS
- table UBUS.call(string object_id, string method_name, table args)

### EXEC
- (int status, string stdout, string stderr) EXEC.run(string executable_path, table args)

### FILE
- string FILE.read(string directory, string filename)

### SYSTEM
- bool SYSTEM.reboot()

### HASH
- string HASH.md5(string input)
- string HASH.sha1(string input)
- string HASH.sha256(string input)

### HMAC
- string HMAC.sha1(string key, string message)
- string HMAC.sha256(string key, string message)

### JSON
- string JSON.encode((table | array) input)

# Existing/Legacy functionality:

### CORE
- CORE.forkshell (WARNING: Unsafe)
- CORE.deferredshell (WARNING: Unsafe)
- CORE.lock
- CORE.unlock
- CORE.b64_encode
- CORE.__interrupt

### JSON
- (table | array) JSON.parse(string json)

### SESSION
- bool SESSION.access(string scope, string object, string method, string permission)

### fs
- fs.writeFragment(string filename, int seek, int length, string base64_data)