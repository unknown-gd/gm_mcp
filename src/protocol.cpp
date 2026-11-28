#include "protocol.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>

namespace mcp {
namespace {

using nlohmann::json;

std::optional<std::string> optional_string(const json &root, const char *key) {
    const auto it = root.find(key);
    if (it == root.end() || it->is_null()) {
        return std::nullopt;
    }
    if (!it->is_string()) {
        return std::nullopt;
    }
    return it->get<std::string>();
}

std::optional<bool> optional_bool(const json &root, const char *key) {
    const auto it = root.find(key);
    if (it == root.end() || it->is_null()) {
        return std::nullopt;
    }
    if (!it->is_boolean()) {
        return std::nullopt;
    }
    return it->get<bool>();
}

std::optional<std::uint32_t> optional_u32(const json &root, const char *key) {
    const auto it = root.find(key);
    if (it == root.end() || it->is_null()) {
        return std::nullopt;
    }
    if (!it->is_number()) {
        return std::nullopt;
    }
    const double number = it->get<double>();
    if (number < 0.0 || number > static_cast<double>(UINT32_MAX)) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(number);
}

} // namespace

const char *realm_name(Realm realm) {
    switch (realm) {
    case Realm::Server:
        return "server";
    case Realm::Menu:
        return "menu";
    case Realm::Client:
        return "client";
    }
    return "server";
}

std::uint16_t default_port_for_realm(Realm realm) {
    switch (realm) {
    case Realm::Server:
        return kDefaultBindPort;
    case Realm::Menu:
        return kDefaultMenuBindPort;
    case Realm::Client:
        return kDefaultClientBindPort;
    }
    return kDefaultBindPort;
}

namespace {

std::optional<std::uint16_t> port_from_env(const char *name) {
    const char *raw = std::getenv(name);
    if (raw == nullptr || raw[0] == '\0') {
        return std::nullopt;
    }
    char *end = nullptr;
    const long value = std::strtol(raw, &end, 10);
    if (end == raw || *end != '\0' || value <= 0 || value > 65535) {
        return std::nullopt;
    }
    return static_cast<std::uint16_t>(value);
}

const char *port_env_for_realm(Realm realm) {
    switch (realm) {
    case Realm::Server:
        return "GM_MCP_PORT";
    case Realm::Menu:
        return "GM_MCP_MENU_PORT";
    case Realm::Client:
        return "GM_MCP_CLIENT_PORT";
    }
    return "GM_MCP_PORT";
}

} // namespace

std::uint16_t resolve_bind_port(Realm realm) {
    if (const auto override = port_from_env(port_env_for_realm(realm))) {
        return *override;
    }
    return default_port_for_realm(realm);
}

Realm detect_realm(bool menu, bool server, bool client) {
    if (menu) {
        return Realm::Menu;
    }
    if (server) {
        return Realm::Server;
    }
    if (client) {
        return Realm::Client;
    }
    return Realm::Server;
}

std::string trim_copy(std::string_view value) {
    std::size_t begin = 0;
    while (begin < value.size() &&
           std::isspace(static_cast<unsigned char>(value[begin])) != 0) {
        ++begin;
    }
    std::size_t end = value.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
        --end;
    }
    return std::string(value.substr(begin, end - begin));
}

bool is_broadcast_target(std::string_view target) {
    std::string lowered = trim_copy(target);
    std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return lowered == "all" || lowered == "tout le monde";
}

std::optional<BridgeRequest> parse_request(std::string_view raw) {
    json root;
    try {
        root = json::parse(raw);
    } catch (const json::exception &) {
        return std::nullopt;
    }

    if (!root.is_object()) {
        return std::nullopt;
    }

    const auto action = optional_string(root, "action");
    if (!action) {
        return std::nullopt;
    }

    BridgeRequest request;
    request.action = std::move(*action);
    request.state = optional_string(root, "state");
    request.code = optional_string(root, "code");
    request.target = optional_string(root, "target");
    request.class_filter = optional_string(root, "class_filter");
    request.custom_check = optional_string(root, "custom_check");
    if (!request.custom_check) {
        // Accept camelCase from some clients.
        request.custom_check = optional_string(root, "customCheck");
    }
    request.limit = optional_u32(root, "limit");
    request.return_result = optional_bool(root, "return_result");
    request.token = optional_string(root, "token");
    return request;
}

std::string command_response(bool ok, std::string_view message) {
    return json{{"ok", ok}, {"message", message}}.dump();
}

std::string error_response(std::string_view error, std::string_view message) {
    return json{{"ok", false}, {"error", error}, {"message", message}}.dump();
}

std::string status_response(bool connected, std::string_view message, Realm realm) {
    return json{{"connected", connected},
                {"message", message},
                {"realm", realm_name(realm)}}
        .dump();
}

std::string exec_result_response(bool ok, std::string_view payload_or_error) {
    if (!ok) {
        return command_response(false, payload_or_error);
    }

    json wrapper;
    try {
        wrapper = json::parse(payload_or_error);
    } catch (const json::exception &) {
        return command_response(false, "Lua result payload is invalid JSON.");
    }

    if (!wrapper.is_object() || !wrapper.contains("value")) {
        return command_response(false, "Lua result payload is missing its value.");
    }

    return json{{"ok", true}, {"result", wrapper.at("value")}}.dump();
}

std::string screenshot_header(bool ok, std::size_t size, std::string_view message) {
    if (!ok) {
        return command_response(false, message.empty() ? "Screenshot failed." : message);
    }
    return json{{"ok", true}, {"format", "jpeg"}, {"size", size}}.dump();
}

} // namespace mcp
