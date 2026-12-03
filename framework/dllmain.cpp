#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "il2cpp-init.h"
#include "main.h"
#include <string>
#include <vector>
#include <cstdio>
#include <cstdint>

#if _VERSION
#include "version.h"
#endif

// Заголовок пакета Discord IPC (ровно 8 байт)
#pragma pack(push, 1)
struct DiscordIpcHeader {
    int32_t opcode; // 0 = Handshake, 1 = Frame, 2 = Close
    int32_t length; // Длина JSON-строки в байтах
};
#pragma pack(pop)

// Функция отправки пакета в Named Pipe
bool SendIpcPacket(HANDLE hPipe, int32_t opcode, const std::string& jsonPayload) {
    DiscordIpcHeader header;
    header.opcode = opcode;
    header.length = static_cast<int32_t>(jsonPayload.size());

    DWORD bytesWritten = 0;
    if (!WriteFile(hPipe, &header, sizeof(header), &bytesWritten, nullptr) || bytesWritten != sizeof(header)) {
        return false;
    }

    if (!WriteFile(hPipe, jsonPayload.data(), header.length, &bytesWritten, nullptr) || bytesWritten != static_cast<DWORD>(header.length)) {
        return false;
    }

    return true;
}

// Основной поток работы с Discord RPC
DWORD WINAPI DiscordRpcThread(LPVOID lpParam) {
    const std::string clientId = "1574388155090604092";
    HANDLE hPipe = INVALID_HANDLE_VALUE;

    for (int i = 0; i < 10; ++i) {
        std::string pipeName = "\\\\.\\pipe\\discord-ipc-" + std::to_string(i);
        hPipe = CreateFileA(
            pipeName.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );

        if (hPipe != INVALID_HANDLE_VALUE) {
            break;
        }
    }

    if (hPipe == INVALID_HANDLE_VALUE) {
        return 1;
    }

    // 1. Handshake (Opcode 0)
    std::string handshakeJson = "{\"v\":1,\"client_id\":\"" + clientId + "\"}";
    if (!SendIpcPacket(hPipe, 0, handshakeJson)) {
        CloseHandle(hPipe);
        return 1;
    }

    // Читаем ответ READY
    char readBuffer[2048];
    DWORD bytesRead = 0;
    ReadFile(hPipe, readBuffer, sizeof(readBuffer), &bytesRead, nullptr);

    // 2. Формируем JSON для статуса:
    // "Играет в Among Us с приватным читом ZetroMenu"
    // Двойной слэш (\\u) передает escape-последовательность напрямую в JSON для Discord
    DWORD pid = GetCurrentProcessId();
    char activityJson[1024];
    snprintf(
        activityJson,
        sizeof(activityJson),
        "{"
        "\"cmd\":\"SET_ACTIVITY\","
        "\"args\":{"
        "\"pid\":%lu,"
        "\"activity\":{"
        "\"details\":\"Playing in Among Us with ZetroMenu"
        "}"
        "},"
        "\"nonce\":\"1\""
        "}",
        pid
    );

    // 3. Отправляем команду SET_ACTIVITY (Opcode 1)
    SendIpcPacket(hPipe, 1, activityJson);

    // 4. Удерживаем соединение открытым
    while (true) {
        Sleep(15000);
        if (!SendIpcPacket(hPipe, 1, activityJson)) {
            break;
        }
    }

    CloseHandle(hPipe);
    return 0;
}

// Единая точка входа DLL
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        DisableThreadLibraryCalls(hModule);
#if _VERSION
        CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)Load, hModule, NULL, NULL);
#else
        CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)Run, hModule, NULL, NULL);
#endif
        // Запускаем поток Discord RPC и закрываем его хендл (поток продолжит работу)
        {
            HANDLE hRpcThread = CreateThread(nullptr, 0, DiscordRpcThread, nullptr, 0, nullptr);
            if (hRpcThread) {
                CloseHandle(hRpcThread);
            }
        }
        break;
    case DLL_PROCESS_DETACH:
#if _VERSION
        FreeLibrary(version_dll);
#endif
        break;
    }
    return TRUE;
}