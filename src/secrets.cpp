#ifdef __APPLE__
#include "secrets.h"
#include <Security/Security.h>
namespace {
struct Ref { // gibt ein CoreFoundation-Objekt am Ende wieder frei
    CFTypeRef p; explicit Ref(CFTypeRef x) : p(x) {} ~Ref() { if (p) CFRelease(p); } Ref(const Ref &) = delete; Ref &operator=(const Ref &) = delete;
};
CFMutableDictionaryRef item(const QString &id) {
    auto d = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    const Ref acc(id.toCFString()); CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword); CFDictionarySetValue(d, kSecAttrService, CFSTR("dev.whirlybyte.snuffle")); CFDictionarySetValue(d, kSecAttrAccount, acc.p);
    return d;
}
}
namespace Secrets {
QString get(const QString &id) {
    auto d = item(id); const Ref dd(d); CFDictionarySetValue(d, kSecReturnData, kCFBooleanTrue); CFDictionarySetValue(d, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef out = nullptr; const OSStatus st = SecItemCopyMatching(d, &out); const Ref o(out); if (st != errSecSuccess || !out) return {};
    auto data = static_cast<CFDataRef>(out); return QString::fromUtf8(reinterpret_cast<const char *>(CFDataGetBytePtr(data)), CFDataGetLength(data));
}
QString set(const QString &id, const QString &label, const QString &secret) {
    const QByteArray u = secret.toUtf8(); const Ref data(CFDataCreate(nullptr, reinterpret_cast<const UInt8 *>(u.constData()), u.size())), name(label.toCFString());
    auto change = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks); const Ref cc(change);
    CFDictionarySetValue(change, kSecValueData, data.p); CFDictionarySetValue(change, kSecAttrLabel, name.p);
    auto d = item(id); const Ref dd(d); OSStatus st = SecItemUpdate(d, change);
    if (st == errSecItemNotFound) { CFDictionarySetValue(d, kSecValueData, data.p); CFDictionarySetValue(d, kSecAttrLabel, name.p); st = SecItemAdd(d, nullptr); }
    if (st == errSecSuccess) return {};
    const Ref why(SecCopyErrorMessageString(st, nullptr)); return why.p ? QString::fromCFString(static_cast<CFStringRef>(why.p)) : QString::number(st);
}
void remove(const QString &id) { const Ref d(item(id)); SecItemDelete(static_cast<CFDictionaryRef>(d.p)); }
}
#else
#include <libsecret/secret.h> // vor Qt, weil GLib "signals" als Namen benutzt
#include "secrets.h"
static const SecretSchema *schema() { static const SecretSchema s = {"dev.whirlybyte.snuffle", SECRET_SCHEMA_NONE, {{"database", SECRET_SCHEMA_ATTRIBUTE_STRING}}, 0, 0, 0, 0, 0, 0, 0, 0}; return &s; }
namespace Secrets {
QString get(const QString &id) {
    char *p = secret_password_lookup_sync(schema(), nullptr, nullptr, "database", id.toUtf8().constData(), nullptr);
    QString r = QString::fromUtf8(p); if (p) secret_password_free(p);
    return r;
}
QString set(const QString &id, const QString &label, const QString &secret) {
    GError *e = nullptr;
    secret_password_store_sync(schema(), SECRET_COLLECTION_DEFAULT, label.toUtf8().constData(), secret.toUtf8().constData(), nullptr, &e, "database", id.toUtf8().constData(), nullptr);
    QString r = e ? QString::fromUtf8(e->message) : QString();
    if (e) g_error_free(e);
    return r;
}
void remove(const QString &id) { secret_password_clear_sync(schema(), nullptr, nullptr, "database", id.toUtf8().constData(), nullptr); }
}
#endif
