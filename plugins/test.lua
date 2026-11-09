#!/usr/bin/lua

local function _echo(opts)
	return opts; 
end

local function ping()
    return {};
end

local function test_uci_get(args)
    local result = UCI.get(args.config);

    if result then
        return result;
    end

    return { no = "bueno!" };
end

local function test_uci_set(args)
        local result = UCI.set(args.config, args.values);

        if result then
                return { girl = "power!" };
        end

        return { no = "bueno!" };
end

local function test_uci_add(args)
        local result = UCI.add(args.config, args.exist_ok, args.values);

        if result then
                return { girl = "power!" };
        end

        return { no = "bueno!" };
end

local function test_uci_commit(args)
        local result = UCI.commit(args.config, args.overwrite);

        if result then
                return { girl = "power!" };
        end

        return { no = "bueno!" };
end

local function test_uci_delete(args)
        local result = UCI.delete(args.config, args.deletions);

        if result then
                return { girl = "power!" };
        end

        return { no = "bueno!" };
end

local function test_exec(args)
        local params = {};
        params[1] = "ping";
        params[2] = "-c";
        params[3] = "1";
        params[4] = args.ping_host;

        local status, stdout, stderr = EXEC.run("/bin/ping", params);
        return { status = status, stdout = stdout, stderr = stderr };
end

return {
	echo = _echo,
	ping = ping,
	uci_get = test_uci_get,
	uci_set = test_uci_set,
	uci_add = test_uci_add,
	uci_commit = test_uci_commit,
	uci_delete = test_uci_delete
}; 
