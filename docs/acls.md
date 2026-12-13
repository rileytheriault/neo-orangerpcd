# Example acl

```
// This is a line comment
// | scope | object | method | permissions |
     rpc     /iwinfo  *        x // Allow users with this acl to execute any method from the /iwinfo object.
     rpc     /uci     get      x // Alow users with this acl to execute the get method from the /uci object.
// | scope | config | section | permissions |
     uci     orange   *         r // Allow users with this acl to read the orangerpcd UCI config.
     uci     firewall *         rw // Alow users with this acl to read and write to the firewall UCI config.
// | config | scope | * | permissions |
     orange  debug    *   r // Returns full stacktrace debug info to RPC clients when methods return errors.  
```

# Builtin acls

### orange debug * r // Clients with this acl will be sent full debug traces
### orange admin accounts rw // Clients with this acl can modify other accounts including their totp secrets
