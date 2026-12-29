#pragma once

#include <windows.h>
#include <sddl.h>

// Makes a registry key refuse changes, even from administrators, until the object goes away.
class ReadOnlyKey {
    HKEY m_key = nullptr;

    void allow(const wchar_t *dacl) {
        PSECURITY_DESCRIPTOR sd = nullptr;
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(dacl, SDDL_REVISION_1, &sd, nullptr)) return;
        RegSetKeySecurity(m_key, DACL_SECURITY_INFORMATION, sd);
        LocalFree(sd);
    }

public:
    ReadOnlyKey(HKEY root, const wchar_t *path) {
        if (RegOpenKeyExW(root, path, 0, WRITE_DAC, &m_key) == ERROR_SUCCESS) allow(L"D:P(A;;KRWD;;;WD)");
    }
    ~ReadOnlyKey() {
        if (!m_key) return;
        allow(L"D:P(A;;KA;;;WD)");
        RegCloseKey(m_key);
    }
    ReadOnlyKey(const ReadOnlyKey &) = delete;
    ReadOnlyKey &operator=(const ReadOnlyKey &) = delete;
};
