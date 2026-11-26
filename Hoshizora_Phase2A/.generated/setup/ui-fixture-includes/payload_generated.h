#pragma once
struct EmbeddedPayload { int resource; const wchar_t* name; const char* sha256; };
static const EmbeddedPayload EmbeddedPayloads[]={{0,L"fixture-unused",""}};
