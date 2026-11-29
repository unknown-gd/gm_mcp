#include "bridge.hpp"
#include "protocol.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>

namespace {

void expect_true(bool condition, const char *label) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", label);
        std::exit(1);
    }
    std::printf("ok: %s\n", label);
}

} // namespace

int main() {
    using mcp::parse_request;

    {
        const auto request = parse_request(R"({"action":"status"})");
        expect_true(request.has_value(), "parses status without token");
        expect_true(request->action == "status", "status action");
        expect_true(!request->token.has_value(), "token absent when omitted");
    }

    {
        const auto request =
            parse_request(R"({"action":"status","token":"secret-token"})");
        expect_true(request.has_value(), "parses status with token");
        expect_true(request->token.has_value(), "token present");
        expect_true(*request->token == "secret-token", "token value preserved");
    }

    {
        const auto request = parse_request(
            R"json({"action":"exec_lua_code","state":"server","code":"print(1)","token":"t"})json");
        expect_true(request.has_value(), "parses exec with token");
        expect_true(request->token == std::optional<std::string>("t"), "exec token");
    }

    {
        const std::string body = mcp::error_response("unauthorized", "Invalid or missing token.");
        expect_true(body.find("\"error\":\"unauthorized\"") != std::string::npos,
                    "unauthorized error code");
        expect_true(body.find("\"ok\":false") != std::string::npos, "unauthorized ok=false");
        expect_true(body.find("Invalid or missing token.") != std::string::npos,
                    "unauthorized message");
    }

    {
        expect_true(!parse_request("not-json").has_value(), "rejects invalid json");
        expect_true(!parse_request(R"({"token":"x"})").has_value(), "rejects missing action");
    }

    {
        using mcp::Realm;
        auto &bridge = mcp::Bridge::instance();
        if (bridge.running()) {
            bridge.stop();
        }
        unsetenv("GM_MCP_HOST");
        unsetenv("GM_MCP_MENU_PORT");
        bridge.set_realm(Realm::Menu);
        std::string host;
        std::uint16_t port = 0;
        bridge.get_endpoint(host, port);
        expect_true(host == "127.0.0.1", "endpoint host default before start");
        expect_true(port == 17906, "endpoint port follows menu realm before start");
    }

    {
        using mcp::Realm;
        // MENU_DLL wins over CLIENT (menu state sets both in GMod).
        expect_true(mcp::detect_realm(/*menu=*/true, /*server=*/false, /*client=*/true) ==
                    Realm::Menu,
                    "detect menu when MENU_DLL");
        expect_true(mcp::detect_realm(false, true, false) == Realm::Server,
                    "detect server when SERVER");
        expect_true(mcp::detect_realm(false, false, true) == Realm::Client,
                    "detect client when CLIENT");
        expect_true(mcp::detect_realm(false, false, false) == Realm::Server,
                    "detect falls back to server");
    }

    {
        using mcp::Realm;
        const std::string menu_status =
            mcp::status_response(true, "Garry's Mod is connected.", Realm::Menu);
        expect_true(menu_status.find("\"realm\":\"menu\"") != std::string::npos,
                    "status includes menu realm");
        expect_true(menu_status.find("\"connected\":true") != std::string::npos,
                    "status keeps connected");
        const std::string server_status =
            mcp::status_response(false, "down", Realm::Server);
        expect_true(server_status.find("\"realm\":\"server\"") != std::string::npos,
                    "status includes server realm");
    }

    {
        using mcp::Realm;
        expect_true(mcp::default_port_for_realm(Realm::Server) == 17905,
                    "server default port 17905");
        expect_true(mcp::default_port_for_realm(Realm::Menu) == 17906,
                    "menu default port 17906");
        expect_true(mcp::default_port_for_realm(Realm::Client) == 17907,
                    "client default port 17907");
        expect_true(std::string_view(mcp::realm_name(Realm::Server)) == "server",
                    "server realm name");
        expect_true(std::string_view(mcp::realm_name(Realm::Menu)) == "menu",
                    "menu realm name");
        expect_true(std::string_view(mcp::realm_name(Realm::Client)) == "client",
                    "client realm name");
    }

    {
        using mcp::Realm;
        // No realm-specific env → defaults (and distinct ports so dual-bind works).
        unsetenv("GM_MCP_PORT");
        unsetenv("GM_MCP_MENU_PORT");
        unsetenv("GM_MCP_CLIENT_PORT");
        expect_true(mcp::resolve_bind_port(Realm::Server) == 17905, "resolve server default");
        expect_true(mcp::resolve_bind_port(Realm::Menu) == 17906, "resolve menu default");
        expect_true(mcp::resolve_bind_port(Realm::Client) == 17907, "resolve client default");
        expect_true(mcp::resolve_bind_port(Realm::Server) != mcp::resolve_bind_port(Realm::Menu),
                    "server and menu ports differ");
    }

    {
        using mcp::Realm;
        setenv("GM_MCP_PORT", "18001", 1);
        setenv("GM_MCP_MENU_PORT", "18002", 1);
        setenv("GM_MCP_CLIENT_PORT", "18003", 1);
        expect_true(mcp::resolve_bind_port(Realm::Server) == 18001, "resolve server env");
        expect_true(mcp::resolve_bind_port(Realm::Menu) == 18002, "resolve menu env");
        expect_true(mcp::resolve_bind_port(Realm::Client) == 18003, "resolve client env");
        unsetenv("GM_MCP_PORT");
        unsetenv("GM_MCP_MENU_PORT");
        unsetenv("GM_MCP_CLIENT_PORT");
    }

    std::printf("all protocol tests passed\n");
    return 0;
}
