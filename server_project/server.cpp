#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../libs/pars_http.h"

using namespace HTTP21;

// сервер

struct Command {
    std::string commandType{};
    Command() { commandType.reserve(65535); }
};

std::mutex mtx_client;

// закрытие клиентского дескриптора и удаление кл. дескриптора из дерева дескрипторов epoll
void clfd_close(int epfd, int client_fd) {
    close(client_fd);
    epoll_ctl(epfd, EPOLL_CTL_DEL, client_fd, nullptr);
}

void handle_client(int epfd, int client_fd, std::map<int, Command>& client_buf) {
    // функция для обработки каждого киента в отдельном потоке
    // {
    //     std::lock_guard<std::mutex> lockend(mtx_client);
    //     std::cout << "Клиент подключился. (Поток: " << std::this_thread::get_id() << ")\n";
    // }

    // errno = 0;

    // Command command;

    while (true) {
        char buf[1024];
        int bytes = recv(client_fd, buf, 1024 - 1, 0);

        if (bytes > 0) {
            buf[bytes] = '\0';
            std::string mini_data(buf, bytes);
            client_buf[client_fd].commandType += mini_data;
        } else {
            // std::lock_guard<std::mutex> lockend(mtx_client);
            if (errno == EAGAIN) {
                std::cout << "Данных для чтения больше нет. <EAGEIN> парсинг данных остановлен. Ожидаем "
                             "новых данных от клиента # "
                          << client_fd << std::endl;
                clfd_close(epfd, client_fd);
                return;
            }
            if (bytes == 0) {
                std::cout << "Клиент № " << client_fd << " штатно закрыл соединение." << std::endl;
                clfd_close(epfd, client_fd);
            } else {
                std::cout << "Ошибка при прочтении данных от клиента № " << client_fd
                          << " Данные не прочитаны. " << strerror(errno) << std::endl;
                clfd_close(epfd, client_fd);
            }

            break;
        }
        if (client_buf[client_fd].commandType.rfind("\r\n\r\n") != std::string::npos) {
            // std::lock_guard<std::mutex> lockend(mtx_client);
            std::cout << "> Данные успешно прочитаны!\nПоступило сообщение:\n"
                      << client_buf[client_fd].commandType << "\n";
            break;
        }
    }
    client_buf[client_fd].commandType.shrink_to_fit();

    // {
    //     std::lock_guard<std::mutex> lokend1(mtx_client);
    //     std::cout << "> Данные успешно прочитаны!\nПоступило сообщение:\n" << command.commandType << "\n";
    //     std::cout << "Поток: " << std::this_thread::get_id() << "\n";
    // }

    /////////////////////////////////////////////////////////////////////////////////////////////////////
    //*************************************************************************************************//
    /////////////////////////////////////////////////////////////////////////////////////////////////////
    // ****************************** РАБОТА С ПОЛУЧЕННЫМИ ДАННЫМИ ************************************//
    /////////////////////////////////////////////////////////////////////////////////////////////////////
    //*************************************************************************************************//
    /////////////////////////////////////////////////////////////////////////////////////////////////////

    // if (send(client_fd, command.commandType.c_str(), command.commandType.size(), 0) < 0) {
    //     {
    //         std::lock_guard<std::mutex> lockend(mtx_client);
    //         std::cout << "Ошибка отправки данных клиенту. (Поток: " << std::this_thread::get_id() << ")
    //         "
    //                   << strerror(errno);
    //     }
    // }
    // {
    //     std::lock_guard<std::mutex> lockend(mtx_client);
    //     std::cout << "Данные успешно отправлены клиенту! Команда: " << command.commandType
    //               << " (Поток: " << std::this_thread::get_id() << ")\n";
    // }

    HTTPrequest pars_result = parse_http(client_buf[client_fd].commandType, ':');

    std::cout << "Грязные данные обработаны и структурированы\nВывожу на экран чистые данные..." << std::endl;

    std::cout << "Method: " << pars_result.metod << '\n';
    std::cout << "Url: " << pars_result.url << '\n';
    std::cout << "Version: " << pars_result.version << '\n';

    for (auto [key, value] : pars_result.headers) {
        std::cout << key << " ====== " << value << '\n';
    }

    /////////////////////////////////////////////////////////////////////////////////////////////////////
    // *************************** КОНЕЦ РАБОТЫ С ПОЛУЧЕННЫМИ ДАННЫМИ *********************************//
    /////////////////////////////////////////////////////////////////////////////////////////////////////

    // close(client_fd);
    // {
    //     std::lock_guard<std::mutex> lockend(mtx_client);
    //     std::cout << "Клиент успешно бработан и закрыт! (Поток: " << std::this_thread::get_id() << ")"
    //               << std::endl;
    // }

    std::cout << "\n=========== Конец вывода данных! ===========" << std::endl;
}

class Server {
   private:
    int serverSock;
    bool runing;

   public:
    Server() : serverSock(-1), runing(false) {}
    ~Server() {
        if (runing) close_command();
    }

    void StartServer() {
        this->serverSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (this->serverSock < 0) {
            std::cerr << "Ошибка создания сокета\n";
            exit(1);
        }

        struct sockaddr_in serverAddress{};
        serverAddress.sin_family = AF_INET;
        serverAddress.sin_port = htons(8080);
        // serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (inet_pton(AF_INET, "127.0.0.1", &serverAddress.sin_addr.s_addr) < 0) {
            std::cerr << "Указан неверный IP адрес. " << strerror(errno);
            exit(1);
        }

        int optval = 1;
        if (setsockopt(serverSock, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(int)) < 0) {
            std::cout << "setsockopt" << std::endl;
        }

        if (bind(this->serverSock, (struct sockaddr*)&serverAddress, sizeof(serverAddress)) < 0) {
            std::cerr << "Ошибка привязки сокета к адресу и порту. " << strerror(errno);
            exit(1);
        }

        std::cout << "Сервер запущен к порту: " << ntohs(serverAddress.sin_port) << "\n";

        if (listen(this->serverSock, 1) < 0) {
            std::cerr << "Ошибка запуска прослушивания входящих соединений. " << strerror(errno);
            exit(1);
        }

        std::cout << "Ожидание подключения клиента..." << std::endl;

        this->runing = true;
    }

    void run() {  // передалеть под epoll
        int epfd = epoll_create1(EPOLL_CLOEXEC);
        struct epoll_event ev{};

        ev.data.fd = this->serverSock;
        ev.events = EPOLLIN;

        epoll_ctl(epfd, EPOLL_CTL_ADD, this->serverSock, &ev);

        struct epoll_event events[EVENTS_MAX];
        std::map<int, Command> client_buf{};

        while (this->runing) {
            short n_wait = epoll_wait(epfd, events, EVENTS_MAX, -1);
            if (n_wait < 0) {
                std::cerr << "Ошибка определения кол-ва готовых сокетов wait: " << std::strerror(errno);
                continue;
            }

            for (short i = 0; i < n_wait; ++i) {
                if (events[i].data.fd == this->serverSock) {
                    // новая клиентура
                    int clientSock = accept(this->serverSock, nullptr, nullptr);
                    std::cout << "Новый клиент подключен! # " << clientSock << std::endl;

                    set_nonbloking(clientSock);
                    ev.data.fd = clientSock;
                    ev.events = EPOLLIN;
                    epoll_ctl(epfd, EPOLL_CTL_ADD, clientSock, &ev);
                    // handle_client(epfd, clientSock);
                    client_buf[clientSock].commandType = "";
                } else {
                    // старая клиентура
                    std::cout << "Старый клиент прислал сообщение! # " << events[i].data.fd << std::endl;
                    handle_client(epfd, events[i].data.fd, client_buf);
                }
            }
            // struct sockaddr_in clientAddress{};
            // socklen_t clientAddressLen = sizeof(clientAddress);

            // int clientSock = accept(this->serverSock, (struct sockaddr*)&clientAddress, &clientAddressLen);
            // if (clientSock < 0) {
            //     if (this->runing == false)
            //         std::cerr << "Ошибка при принятии входящего соединения. " << strerror(errno);
            //     continue;
            // }
            // char client_ip[INET_ADDRSTRLEN];
            // inet_ntop(AF_INET, &clientAddress.sin_addr, client_ip, INET_ADDRSTRLEN);
            // std::cout << "Подключен новый клиент: " << client_ip << "\t:\t" <<
            // ntohs(clientAddress.sin_port)
            //           << std::endl;

            // std::thread client_thread(handle_client, clientSock);
            // client_thread.detach();
        }
    }

    int set_nonbloking(int fd) {
        int flag = fcntl(fd, F_GETFL, 0);
        return fcntl(fd, F_SETFL, flag | O_NONBLOCK);
    }

    void close_command() {
        this->runing = false;
        shutdown(this->serverSock, 2);

        if (this->serverSock != -1) {
            close(this->serverSock);
            this->serverSock = -1;
        }
    }
};

int main(int argc, char* argv[]) {
    Server server;
    server.StartServer();
    server.run();

    return 0;
}