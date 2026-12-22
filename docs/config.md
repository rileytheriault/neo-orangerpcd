Orange Config
=============

The main config file is installed into uci config directory (/etc/config/)
and is called 'orange'. Valid sections are outlined below. 

user
-----

This section defines a UNIX user. Password hashes are retrieved from /etc/shadow.
You can specify a list of acl files that will be loaded for that
particular user (note that this is not individual acls, but rather acl files
that contain actual acl definitions). All acls are loaded from
/usr/share/orange/acl/ directory. Wildcards are allowed.  

```
config user admin
    option allow_login '1'
    list acls 'juci*'
    list acls 'user-admin'
    option totp_enabled '1'
    option totp_time_step '30'
    option totp_secret 'PCDQYB4XIMAIMQPKASAE5W4N2T26KP25'
    
config user root
    list acls 'user-admin'
```

The above section defines a user 'admin' and first adds all acl files that
start with 'juci' (juci acl files in this case) and the second line adds
special acls that are defined for admin user on the system. You can add as many
acls as you like. The order of acls matter in this case because we can 'negate'
acls in subsequent files (ie disable them) by using the '!' character in the
acl file (see documentation about acls).

group
-----

This section defines a UNIX group. Acls are loaded the same way as users.
Any added users in a group will be granted the acls of that group.

```
config group administrators
    list acls 'user-admin'
```

### Example acl:
```
// Scope | Object | Method | Permissions
rpc        /iwinfo  devices  x
rpc        /iwinfo  info     x
rpc        /uci     *        x
uci        orange   *        rw
uci        firewall *        r
```