// macOS backend: Keychain Services (Security framework, C API).
// Compiled only on Darwin (see CMakeLists.txt).

#include "settings/SecretStore.h"

#include <QDebug>

#import <Foundation/Foundation.h>
#include <Security/Security.h>

namespace {

NSDictionary* baseQuery(const QString& key)
{
    return @{
        (__bridge id)kSecClass: (__bridge id)kSecClassGenericPassword,
        (__bridge id)kSecAttrService: @"TransAI",
        (__bridge id)kSecAttrAccount: key.toNSString(),
    };
}

class MacKeychainStore : public SecretStore
{
public:
    ReadResult read(const QString& key) override
    {
        NSMutableDictionary* query = [baseQuery(key) mutableCopy];
        query[(__bridge id)kSecReturnData] = @YES;
        CFTypeRef result = nullptr;
        const OSStatus status = SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
        if (status == errSecItemNotFound) {
            return {Status::Absent};
        }
        if (status != errSecSuccess) {
            qWarning() << "SecretStore read failed, OSStatus:" << status;
            return {Status::Error};
        }
        NSData* data = (__bridge_transfer NSData*)result;
        return {Status::Present, QString::fromUtf8(static_cast<const char*>(data.bytes),
                                                   static_cast<qsizetype>(data.length))};
    }

    bool write(const QString& key, const QString& value) override
    {
        NSDictionary* query = baseQuery(key);
        NSDictionary* attributes = @{
            (__bridge id)kSecValueData: [value.toNSString() dataUsingEncoding:NSUTF8StringEncoding]
        };
        OSStatus status = SecItemUpdate((__bridge CFDictionaryRef)query,
                                        (__bridge CFDictionaryRef)attributes);
        if (status == errSecItemNotFound) {
            NSMutableDictionary* item = [query mutableCopy];
            [item addEntriesFromDictionary:attributes];
            status = SecItemAdd((__bridge CFDictionaryRef)item, nullptr);
        }
        if (status != errSecSuccess) {
            qWarning() << "SecretStore write failed, OSStatus:" << status;
        }
        return status == errSecSuccess;
    }

    bool remove(const QString& key) override
    {
        const OSStatus status = SecItemDelete((__bridge CFDictionaryRef)baseQuery(key));
        return status == errSecSuccess || status == errSecItemNotFound;
    }
};

} // namespace

std::unique_ptr<SecretStore> createPlatformSecretStore()
{
    return std::make_unique<MacKeychainStore>();
}
