#pragma once
struct EmbeddedPayload { int resource; const wchar_t* name; const char* sha256; };
static const EmbeddedPayload EmbeddedPayloads[]={
 {200,L"Hoshizora.exe","040b7e536b44c3cbea527d2c74ebaef5b31c640774f5e032cbd6c7bde42d49f3"},
 {201,L"HoshizoraService.exe","afeb8967c59ed411c505d7d1858ef1846a9375129adfb3b6626d8cb90946d9b8"},
 {202,L"HoshizoraSession.exe","06cc1466aa6f36736a186e3b48e8399a9a84e0d6141e3b3dd3c3055aa176683d"},
 {203,L"Uninstall.exe","28cdcdf5ed74d8c1427be95938da32c3c3cf9143aa28aef345abe3fc0b0be091"},
 {204,L"THIRD_PARTY_NOTICES.md","9cf6cecf06657f0c9e2c38c8a8f33619445d0322449e53d9edf7757c9510873c"},
 {205,L"DEPLOYMENT.txt","0f62e84e0787c97cdd80aea85fc79d2b522ea44e3a9b8ac86e86f7dab30b72b6"},
};

