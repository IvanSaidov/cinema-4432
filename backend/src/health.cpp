#include <iostream>
#include <cstdlib>

int main() {
    const char* method = std::getenv("REQUEST_METHOD");

    std::cout << "Content-Type: text/html; charset=UTF-8\r\n";
    std::cout << "\r\n";

    std::cout << R"(
<!DOCTYPE html>
<html lang="ru">
<head>
    <meta charset="UTF-8">
    <title>Проверка CGI</title>
</head>
<body>
    <h1>АИС киноцентра</h1>
    <h2>Проверка серверной части</h2>

    <p>CGI-сервис работает.</p>
    <p>Язык программирования: C++17</p>
    <p>Веб-сервер: Apache2</p>
)";

    std::cout << "<p>HTTP-метод: "
              << (method ? method : "UNKNOWN")
              << "</p>\n";

    std::cout << R"(
    <p>Статус: OK</p>
    <a href="/">На главную</a>
</body>
</html>
)";

    return 0;
}
