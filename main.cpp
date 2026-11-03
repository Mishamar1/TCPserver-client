#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>

std::mutex mein_mutex;

constexpr std::size_t BUFFER_SIZE = 1024;

void client_processing(int clientSock) {
    {
        std::lock_guard<std::mutex> locktut(mein_mutex);
        std::cout << "Клиент подключен\nПоток нового клиента : " << std::this_thread::get_id() << "\n ";
    }
    char buf_char[1024];
    std::string buf_str{};
    int buf_byte = 1;

    while (buf_byte) {
        buf_byte = recv(clientSock, buf_char, 1024 - 1, 0);
        std::string str(buf_char, buf_byte);
        buf_str += str;
        if (buf_byte < 1) {
            if (buf_byte < 0) {
                std::cerr << "Произошла ошибка считывания данных от клиента: " << strerror(errno);
                exit(1);
            } else if (buf_byte == 0) {
                std::cout << "Все данные получены, начинаю обработку...\n";
            }
        }
    }

    std::cout << buf_str << "\0";
    std::cout << "Клиент отключен!" << std::endl;

    close(clientSock);
}

int main(int argc, char* argv[]) {
    int serverSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (serverSock < 0) {
        std::cerr << "Ошибка привязки сокета: " << strerror(errno);
        exit(1);
    }

    struct sockaddr_in sockAddr{};
    sockAddr.sin_family = AF_INET;
    sockAddr.sin_port = htons(8080);
    if (inet_pton(AF_INET, "127.0.0.1", &sockAddr.sin_addr.s_addr) < 0) {
        std::cerr << "Ошибка привязски IP: " << strerror(errno);
        exit(1);
    }

    if (bind(serverSock, (struct sockaddr*)&sockAddr, sizeof(sockAddr)) < 0) {
        std::cerr << "Ошибка всязывания сокета с адресом сокета: " << strerror(errno);
        exit(1);
    }

    if (listen(serverSock, 0) < 0) {
        std::cerr << "Ошибка постановки сокета на прослушивание: " << strerror(errno);
        exit(1);
    }

    int epfd = epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 1) {
        std::cerr << "Не удалось получить корректный файловый дескриптор для Epoll: " << strerror(errno);
        exit(1);
    }

    struct epoll_event ev{};

    std::cout << "Ожидание подключения клиента...\n";

    while (true) {
        struct sockaddr_in clientAddr{};
        socklen_t clientAddrLen = sizeof(clientAddr);

        int clientSock = accept(serverSock, (struct sockaddr*)&clientAddr, &clientAddrLen);
        if (clientSock < 0) {
            std::cerr << "Ошибка приема нового клиента: " << strerror(errno);
            continue;
        }

        std::thread client_thread(client_processing, clientSock);
        client_thread.detach();
    }

    close(serverSock);

    return 0;
}