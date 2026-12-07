Orange Config
=============

The main config file is installed into uci config directory (usually
/etc/config/) and is called 'orange'. Valid sections are outlined below. 

login
-----

This section defines a login user. Password hashes are stored in /etc/shadow.
Under login you can specify a list of acl files that will be loaded for that
particular user (note that this is not individual acls, but rather acl files
that contain actual acl definitions). All acls are loaded from
/usr/lib/orange/acl/ directory. Wildcards are allowed.  

````
config login admin
    list acls 'juci*'
    list acls 'user-admin'
    option totp_enabled '1'
    option totp_time_step '30'
    option totp_secret 'PCDQYB4XIMAIMQPKASAE5W4N2T26KP25'
````

The above section defines a user 'admin' and first adds all acl files that
start with 'juci' (juci acl files in this case) and the second line adds
special acls that are defined for admin user on the system. You can add as many
acls as you like. The order of acls matter in this case because we can 'negate'
acls in subsequent files (ie disable them) by using the '!' character in the
acl file (see documentation about acls). 

### Example acl:
```
// Scope | Object | Method | Permissions
rpc        /iwinfo  devices  x
rpc        /iwinfo  info     x
rpc        /uci     *        x
uci        orange   *        rw
uci        firewall *        r
```