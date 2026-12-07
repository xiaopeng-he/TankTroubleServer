#include "server/Server.h"
#include "tinyorm/conf.h"
#include <mysql.h>
#include <arpa/inet.h>
#include <charconv>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace {
namespace fs = std::filesystem;
using Database = TankTrouble::Server::Database;

std::string setting(const char* key, const char* fallback = "") {
    const char* value = std::getenv(key);
    return value ? value : fallback;
}

uint16_t portSetting(const char* key, const char* fallback, int maximum) {
    const auto value = setting(key, fallback);
    int port = 0;
    const char* end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, port);
    if (parsed.ec != std::errc{} || parsed.ptr != end || port < 1 || port > maximum)
        throw std::runtime_error(std::string(key) + " must be between 1 and " + std::to_string(maximum));
    return static_cast<uint16_t>(port);
}

void prepareDatabase(const Database& database, const fs::path& resources) {
    std::ifstream schema(resources / "schema.sql");
    if (!schema)
        throw std::runtime_error("cannot open " + (resources / "schema.sql").string());
    const std::string sql{std::istreambuf_iterator<char>(schema), std::istreambuf_iterator<char>()};
    std::unique_ptr<MYSQL, decltype(&mysql_close)> connection(mysql_init(nullptr), mysql_close);
    if (!connection)
        throw std::runtime_error("cannot initialize the database connection");
    if (!mysql_real_connect(connection.get(), database.host.c_str(), database.user.c_str(),
                            database.password.c_str(), database.name.c_str(), database.port, nullptr, 0))
        throw std::runtime_error(std::string("database connection failed: ") + mysql_error(connection.get()));
    if (mysql_query(connection.get(), sql.c_str()))
        throw std::runtime_error(std::string("cannot prepare user_info: ") + mysql_error(connection.get()));
}

fs::path loadRules() {
    const auto workingDirectory = fs::current_path();
    const auto bin = fs::canonical("/proc/self/exe").parent_path();
    auto resources = bin / TANKTROUBLE_DATA_DIR;
    if (!fs::is_regular_file(resources / "rules.json"))
        resources = bin;  // CMake also places rules.json beside the build-tree executable.
    if (!fs::is_regular_file(resources / "rules.json"))
        throw std::runtime_error("cannot find the installed rules.json");
    // The pinned ORM reads rules.json once, using the process working directory.
    fs::current_path(resources);
    Config::getInstance();
    fs::current_path(workingDirectory);
    return resources;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "tanktrouble-server " << TANKTROUBLE_VERSION << '\n';
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        std::cout << "Usage: tanktrouble-server [--help | --version]\n"
                     "Configure binding with TANKTROUBLE_BIND_ADDRESS and TANKTROUBLE_PORT (TCP, UDP = TCP + 1).\n"
                     "Configure MariaDB with TANKTROUBLE_DB_HOST, TANKTROUBLE_DB_PORT, TANKTROUBLE_DB_USER,\n"
                     "TANKTROUBLE_DB_PASSWORD and TANKTROUBLE_DB_NAME. See the installed README.md.\n";
        return 0;
    }
    if (argc != 1) {
        std::cerr << "Usage: tanktrouble-server [--help | --version]\n";
        return 2;
    }
    try {
        const auto address = setting("TANKTROUBLE_BIND_ADDRESS", "0.0.0.0");
        in_addr ipv4{};
        if (::inet_pton(AF_INET, address.c_str(), &ipv4) != 1)
            throw std::runtime_error("TANKTROUBLE_BIND_ADDRESS must be an IPv4 address");
        const auto port = portSetting("TANKTROUBLE_PORT", "8080", 65534);
        const Database database{setting("TANKTROUBLE_DB_HOST", "localhost"),
            portSetting("TANKTROUBLE_DB_PORT", "3306", 65535), setting("TANKTROUBLE_DB_USER", "tanktrouble"),
            setting("TANKTROUBLE_DB_PASSWORD"), setting("TANKTROUBLE_DB_NAME", "tank_trouble")};
        const auto resources = loadRules();
        prepareDatabase(database, resources);
        TankTrouble::Server server(address, port, database);
        std::cout << "TankTrouble listening on " << address << " (TCP " << port
                  << ", UDP " << port + 1 << ")" << std::endl;
        server.serve();
    } catch (const std::exception& error) {
        std::cerr << "tanktrouble-server: " << error.what() << '\n';
        return 1;
    }
}
