#define MYLIB_EXPORTS
#include "discord_rpc.h"
#include <windows.h>
#include <cstdint>
#include <string>
#include <ctime>

static HANDLE g_hPipe = INVALID_HANDLE_VALUE;
static const char* CLIENT_ID = "1574388155090604092"; // Замените на ваш Application ID

// Вспомогательная функция отправки бинарного пакета в Pipe
static bool SendDiscordPacket(uint32_t opcode, const std::string& jsonPayload) {
    if (g_hPipe == INVALID_HANDLE_VALUE) return false;

    uint32_t length = static_cast<uint32_t>(jsonPayload.size());
    
    // Собираем заголовок (8 байт: opcode + length)
    uint32_t header[2] = { opcode, length };
    DWORD written = 0;

    if (!WriteFile(g_hPipe, header, sizeof(header), &written, nullptr) || written != sizeof(header)) {
        return false;
    }
    if (!WriteFile(g_hPipe, jsonPayload.data(), length, &written, nullptr) || written != length) {
        return false;
    }
    return true;
}

// Чтение ответа (чтобы не забивать буфер канала Discord)
static void ReadDiscordResponse() {
    if (g_hPipe == INVALID_HANDLE_VALUE) return;
    
    uint32_t header[2] = { 0 };
    DWORD read = 0;
    if (ReadFile(g_hPipe, header, sizeof(header), &read, nullptr) && read == sizeof(header)) {
        if (header[1] > 0 && header[1] < 65536) {
            std::string buffer(header[1], '\0');
            ReadFile(g_hPipe, &buffer[0], header[1], &read, nullptr);
        }
    }
}

bool StartZetroDiscordRPC() {
    // 1. Ищем открытый канал Discord (от discord-ipc-0 до discord-ipc-9)
    for (int i = 0; i < 10; ++i) {
        std::string pipeName = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
        g_hPipe = CreateFileA(
            pipeName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0, nullptr, OPEN_EXISTING, 0, nullptr
        );
        if (g_hPipe != INVALID_HANDLE_VALUE) break;
    }

    if (g_hPipe == INVALID_HANDLE_VALUE) return false; // Discord не запущен

    // 2. Отправляем Handshake (Opcode = 0)
    std::string handshake = std::string(R"({"v":1,"client_id":")") + CLIENT_ID + R"("})";
    if (!SendDiscordPacket(0, handshake)) {
        StopZetroDiscordRPC();
        return false;
    }
    ReadDiscordResponse(); // Ждём подтверждения READY от Discord

    // 3. Формируем JSON со статусом в чистом UTF-8
    const char* detailsUtf8 = reinterpret_cast<const char*>(u8"Играет в Among Us с ZetroMenu");
    const char* stateUtf8   = reinterpret_cast<const char*>(u8"В игре");
    const char* imgTextUtf8 = reinterpret_cast<const char*>(u8"ZetroMenu");
    
    DWORD pid = GetCurrentProcessId();
    int64_t now = static_cast<int64_t>(std::time(nullptr));

    std::string presenceJson = 
        std::string(R"({"cmd":"SET_ACTIVITY","args":{"pid":)") + std::to_string(pid) +
        R"(,"activity":{"details":")" + detailsUtf8 +
        R"(","state":")" + stateUtf8 +
        R"(","timestamps":{"start":)" + std::to_string(now) +
        R"(},"assets":{"large_image":"zetro_logo","large_text":")" + imgTextUtf8 +
        R"("}}},"nonce":"1"})";

    // 4. Отправляем статус (Opcode = 1)
    if (!SendDiscordPacket(1, presenceJson)) {
        StopZetroDiscordRPC();
        return false;
    }
    ReadDiscordResponse();

    return true;
}

void StopZetroDiscordRPC() {
    if (g_hPipe != INVALID_HANDLE_VALUE) {
        SendDiscordPacket(2, "{}"); // Opcode 2 = Close
        CloseHandle(g_hPipe);
        g_hPipe = INVALID_HANDLE_VALUE;
    }
}
