#include "http/request.hpp"

#include <charconv>
#include <cstdlib>
#include <iostream>

namespace http {

namespace {

constexpr std::size_t MAX_REQUEST_SIZE = 8192;

std::string getEnv(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;

    return -1;
}

std::string urlDecode(const std::string& value) {
    std::string result;

    for (std::size_t i = 0; i < value.size(); ++i) {
        char c = value[i];

        if (c == '+') {
            result += ' ';
        } else if (c == '%') {
            if (i + 2 >= value.size()) {
                throw RequestError(400, "Invalid URL encoding");
            }

            int high = hexValue(value[i + 1]);
            int low = hexValue(value[i + 2]);

            if (high < 0 || low < 0) {
                throw RequestError(400, "Invalid URL encoding");
            }

            char decoded = static_cast<char>(high * 16 + low);

            if (decoded == '\0') {
                throw RequestError(400, "Invalid parameter");
            }

            result += decoded;
            i += 2;
        } else {
            result += c;
        }
    }

    return result;
}

Params parseParams(const std::string& data) {
    Params params;
    std::size_t start = 0;

    while (start < data.size()) {
        auto end = data.find('&', start);

        if (end == std::string::npos) {
            end = data.size();
        }

        auto pair = data.substr(start, end - start);
        auto separator = pair.find('=');

        if (separator == std::string::npos) {
            throw RequestError(400, "Invalid parameter format");
        }

        auto key = urlDecode(pair.substr(0, separator));
        auto value = urlDecode(pair.substr(separator + 1));

        if (key.empty() || params.count(key) != 0) {
            throw RequestError(400, "Empty or duplicate parameter");
        }

        params.emplace(key, value);
        start = end + 1;
    }

    return params;
}

}

Request Request::read() {
    Request request;
    request.method = getEnv("REQUEST_METHOD");

    if (request.method == "GET") {
        auto query = getEnv("QUERY_STRING");

        if (query.size() > MAX_REQUEST_SIZE) {
            throw RequestError(414, "Query is too large");
        }

        request.params = parseParams(query);

    } else if (request.method == "POST") {
        auto contentType = getEnv("CONTENT_TYPE");
        contentType = contentType.substr(
            0, contentType.find(';')
        );

        if (contentType != "application/x-www-form-urlencoded") {
            throw RequestError(415, "Unsupported content type");
        }

        auto lengthText = getEnv("CONTENT_LENGTH");
        std::size_t length = 0;

        auto result = std::from_chars(
            lengthText.data(),
            lengthText.data() + lengthText.size(),
            length
        );

        if (result.ec != std::errc{} ||
            result.ptr != lengthText.data() + lengthText.size()) {
            throw RequestError(400, "Invalid content length");
        }

        if (length > MAX_REQUEST_SIZE) {
            throw RequestError(413, "Request body is too large");
        }

        std::string body(length, '\0');

        if (length > 0) {
            std::cin.read(
                body.data(),
                static_cast<std::streamsize>(length)
            );

            if (std::cin.gcount() !=
                static_cast<std::streamsize>(length)) {
                throw RequestError(400, "Incomplete request body");
            }
        }

        request.params = parseParams(body);

    } else {
        throw RequestError(405, "Method not allowed");
    }

    return request;
}

int Request::requirePositiveInt(const std::string& name) const {
    auto it = params.find(name);

    if (it == params.end()) {
        throw RequestError(400, "Missing parameter: " + name);
    }

    const auto& text = it->second;
    int value = 0;

    auto result = std::from_chars(
        text.data(),
        text.data() + text.size(),
        value
    );

    if (result.ec != std::errc{} ||
        result.ptr != text.data() + text.size() ||
        value <= 0) {
        throw RequestError(400, "Invalid parameter: " + name);
    }

    return value;
}

}
