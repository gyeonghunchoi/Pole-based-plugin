#include "KeyVault.h"

#if JUCE_WINDOWS
 #define NOMINMAX
 #include <windows.h>
 #include <wincred.h>
 #pragma comment (lib, "Advapi32.lib")
#endif

namespace cef::KeyVault
{

#if JUCE_WINDOWS

static constexpr auto targetName = L"CEFilter/ApiKey";

juce::String load()
{
    PCREDENTIALW credential = nullptr;

    if (! CredReadW (targetName, CRED_TYPE_GENERIC, 0, &credential))
        return {};

    const auto key = juce::String::fromUTF8 (reinterpret_cast<const char*> (credential->CredentialBlob), (int) credential->CredentialBlobSize);
    CredFree (credential);
    return key;
}

bool save (const juce::String& key)
{
    const auto bytes = key.toStdString();
    CREDENTIALW credential {};
    credential.Type = CRED_TYPE_GENERIC;
    credential.TargetName = const_cast<LPWSTR> (targetName);
    credential.UserName = const_cast<LPWSTR> (L"CEFilter");
    credential.CredentialBlobSize = (DWORD) bytes.size();
    credential.CredentialBlob = reinterpret_cast<LPBYTE> (const_cast<char*> (bytes.data()));
    credential.Persist = CRED_PERSIST_LOCAL_MACHINE;
    return CredWriteW (&credential, 0) != FALSE;
}

void remove()    { CredDeleteW (targetName, CRED_TYPE_GENERIC, 0); }

#else

static juce::String memoryOnly;

juce::String load()                     { return memoryOnly; }
bool save (const juce::String& key)     { memoryOnly = key; return false; }
void remove()                           { memoryOnly.clear(); }

#endif

} // namespace cef::KeyVault
