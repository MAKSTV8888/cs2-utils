// TCP-сервер моста. Один поток, один клиент за раз (программа — единственный
// потребитель; нескольких клиентов не поддерживаем осознанно, это упрощает
// синхронизацию доступа к базе IDA).

#include <bridge.h>
#include <commands.h>

#include <ida.hpp>
#include <kernwin.hpp>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>

#pragma comment(lib, "ws2_32.lib")

namespace bridge {
    namespace {

        SOCKET g_listen = INVALID_SOCKET;
        SOCKET g_client = INVALID_SOCKET;
        std::thread g_thread;
        std::atomic<bool> g_stop{false};
        std::atomic<bool> g_running{false};
        std::string g_portFile;

        // IDA живёт в одном потоке, а сервер — в другом. Все обращения к базе
        // должны идти через execute_sync, иначе получим падение.
        //
        // В 9.3 execute_sync принимает только exec_request_t, формы с
        // указателем на функцию с void* больше нет.
        class CommandRequest : public exec_request_t {
        public:
            CommandRequest(const std::string& req, std::string& out)
                : request_(req), response_(out) {}

            ssize_t idaapi execute() override {
                response_ = commands::handle(request_);
                return 0;
            }

        private:
            const std::string& request_;
            std::string& response_;
        };

        std::string dispatch(const std::string& request) {
            std::string response;

            // MFF_WRITE — разрешаем команды, меняющие базу (set_name, set_cmt).
            CommandRequest req(request, response);
            execute_sync(req, MFF_WRITE);

            if (response.empty())
                return R"({"id":0,"ok":false,"error":"execute_sync failed"})";

            return response;
        }

        bool sendAll(SOCKET s, const std::string& data) {
            const char* p = data.data();
            size_t left = data.size();
            while (left > 0) {
                int n = ::send(s, p, static_cast<int>(left), 0);
                if (n <= 0)
                    return false;
                p += n;
                left -= static_cast<size_t>(n);
            }
            return true;
        }

        void handleClient(SOCKET c) {
            std::string buf;
            buf.reserve(64 * 1024);
            char chunk[8192];

            while (!g_stop && isRunning() && g_client != INVALID_SOCKET) {
                int n = ::recv(c, chunk, sizeof(chunk), 0);
                if (n <= 0)
                    break;

                buf.append(chunk, static_cast<size_t>(n));

                // Разбираем построчно: один запрос = одна строка.
                size_t pos;
                while ((pos = buf.find('\n')) != std::string::npos) {
                    std::string line = buf.substr(0, pos);
                    buf.erase(0, pos + 1);
                    if (line.empty())
                        continue;

                    std::string response = dispatch(line);
                    response.push_back('\n');
                    if (!sendAll(c, response))
                        return;
                }
            }
        }

        void serverLoop() {
            while (!g_stop) {
                SOCKET c = ::accept(g_listen, nullptr, nullptr);
                if (c == INVALID_SOCKET) {
                    if (g_stop)
                        break;
                    // Отказ по таймауту — просто ждём следующего.
                    continue;
                }

                g_client = c;
                handleClient(c);
                g_client = INVALID_SOCKET;
                ::closesocket(c);
            }
        }

        std::string writePortFile() {
            // Пустой путь — режим ручного запуска IDA: файл не нужен,
            // номер порта сообщим только в Output window.
            if (g_portFile.empty()) {
                sockaddr_in addr{};
                int len = sizeof(addr);
                if (::getsockname(g_listen, reinterpret_cast<sockaddr*>(&addr), &len) != 0)
                    return {};
                char buf[32];
                qsnprintf(buf, sizeof(buf), "%u", ntohs(addr.sin_port));
                return buf;
            }

            std::ofstream f(g_portFile, std::ios::trunc);
            if (!f.is_open())
                return {};

            sockaddr_in addr{};
            int len = sizeof(addr);
            if (::getsockname(g_listen, reinterpret_cast<sockaddr*>(&addr), &len) != 0)
                return {};

            char buf[32];
            qsnprintf(buf, sizeof(buf), "%u", ntohs(addr.sin_port));
            f << buf << "\n";
            return buf;
        }

    } // namespace

    bool start(const std::string& portFile) {
        if (g_running)
            return true;

        g_portFile = portFile;

        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
            return false;

        g_listen = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (g_listen == INVALID_SOCKET) {
            WSACleanup();
            return false;
        }

        // Только петля: наружу порт не отдаём ни при каких настройках.
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0; // система выберет свободный

        if (::bind(g_listen, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
            ::closesocket(g_listen);
            g_listen = INVALID_SOCKET;
            WSACleanup();
            return false;
        }

        if (::listen(g_listen, 4) != 0) {
            ::closesocket(g_listen);
            g_listen = INVALID_SOCKET;
            WSACleanup();
            return false;
        }

        std::string port = writePortFile();
        if (port.empty()) {
            // Порт занялся, но узнать его не удалось — не отдаём наружу
            // неизвестный порт, честно падаем.
            ::closesocket(g_listen);
            g_listen = INVALID_SOCKET;
            WSACleanup();
            return false;
        }

        g_stop = false;
        g_running = true;
        g_thread = std::thread(serverLoop);

        if (portFile.empty())
            msg("[cs2_bridge] listening on 127.0.0.1:%s (файл порта не создаётся)\n",
                port.c_str());
        else
            msg("[cs2_bridge] listening on 127.0.0.1:%s (port file: %s)\n",
                port.c_str(), portFile.c_str());

        return true;
    }

    void stop() {
        if (!g_running)
            return;

        g_stop = true;
        g_running = false;

        if (g_client != INVALID_SOCKET) {
            ::shutdown(g_client, SD_BOTH);
            ::closesocket(g_client);
            g_client = INVALID_SOCKET;
        }

        if (g_listen != INVALID_SOCKET) {
            ::closesocket(g_listen);
            g_listen = INVALID_SOCKET;
        }

        if (g_thread.joinable())
            g_thread.join();

        // Файл порта удаляем: программа по его отсутствию понимает, что IDA закрыта.
        if (!g_portFile.empty())
            DeleteFileA(g_portFile.c_str());

        WSACleanup();
    }

    bool isRunning() {
        return g_running;
    }

} // namespace bridge
