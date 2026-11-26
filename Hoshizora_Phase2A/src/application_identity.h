#pragma once
// Product naming is separate from the retained v7 wire/storage ownership contract.
namespace hoshizora {
inline constexpr wchar_t ProductName[]=L"HOSHIZORA RGB Control Center";
inline constexpr wchar_t GuiBinary[]=L"Hoshizora.exe";
inline constexpr wchar_t ServiceBinary[]=L"HoshizoraService.exe";
inline constexpr wchar_t SessionBinary[]=L"HoshizoraSession.exe";
inline constexpr wchar_t ServiceDisplayName[]=L"HOSHIZORA Lighting Service";
inline constexpr wchar_t LegacySessionBinary[]=L"LedRgbSession.exe";
// Beta 12 keeps the inherited physical-owner mutex and service protocol. Its
// per-user session settings are isolated from prior beta folders; the legacy
// Luma profile is never moved.
}
