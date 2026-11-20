#pragma once
#include <juce_cryptography/juce_cryptography.h>
#include <optional>

// Licencias firmadas sin servidor: la tienda (o tools/LicenseTool) firma
// «email|producto|fecha» con la clave privada RSA y el plugin lo comprueba
// con la pública. La clave privada nunca está en el repo.
//
// Formato: DG1-<payload en base64>.<firma en hexadecimal>
namespace licensing
{
inline constexpr const char* productId = "deguevara-drummer-1";

// Clave pública (la privada la genera `LicenseTool keygen`)
inline juce::RSAKey publicKey()
{
    return juce::RSAKey (DG_LICENSE_PUBLIC_KEY);
}

struct License
{
    juce::String email;
    juce::String product;
    juce::String issued; // AAAA-MM-DD
};

inline juce::BigInteger digest (const juce::String& payload)
{
    juce::SHA256 sha (payload.toUTF8());
    juce::BigInteger v;
    v.loadFromMemoryBlock (sha.getRawData());
    return v;
}

inline juce::String sign (const License& l, const juce::RSAKey& privateKey)
{
    const auto payload = l.email.trim() + "|" + l.product + "|" + l.issued;
    auto sig = digest (payload);
    if (! privateKey.applyToValue (sig))
        return {};
    return "DG1-" + juce::Base64::toBase64 (payload) + "." + sig.toString (16);
}

inline std::optional<License> verify (const juce::String& key, const juce::RSAKey& pub)
{
    const auto k = key.removeCharacters (" \t\r\n");
    if (! k.startsWith ("DG1-") || ! k.contains ("."))
        return std::nullopt;

    juce::MemoryOutputStream decoded;
    if (! juce::Base64::convertFromBase64 (decoded, k.fromFirstOccurrenceOf ("DG1-", false, false).upToFirstOccurrenceOf (".", false, false)))
        return std::nullopt;
    const auto payload = decoded.toString();

    juce::BigInteger sig;
    sig.parseString (k.fromFirstOccurrenceOf (".", false, false), 16);
    if (sig.isZero() || ! pub.applyToValue (sig) || sig != digest (payload))
        return std::nullopt;

    juce::StringArray parts;
    parts.addTokens (payload, "|", "");
    if (parts.size() != 3 || parts[1] != productId)
        return std::nullopt;
    return License { parts[0], parts[1], parts[2] };
}

// Licencia de este ordenador, guardada en la carpeta de datos del usuario
class LicenseState
{
public:
    LicenseState() { load(); }

    bool isLicensed() const { return current.has_value(); }
    juce::String licensee() const { return current ? current->email : juce::String(); }

    // El texto de la licencia activa: es la credencial del músico ante el servicio del batería
    juce::String key() const { return current ? file().loadFileAsString().removeCharacters (" \t\r\n") : juce::String(); }

    bool activate (const juce::String& key)
    {
        auto l = verify (key, publicKey());
        if (! l)
            return false;
        file().getParentDirectory().createDirectory();
        file().replaceWithText (key.trim());
        current = l;
        return true;
    }

    void deactivate()
    {
        file().deleteFile();
        current.reset();
    }

    // Fichero de la licencia en este ordenador (la carpeta guarda también otros datos del usuario)
    static juce::File file()
    {
        auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #if JUCE_MAC
        base = base.getChildFile ("Application Support"); // en macOS lo anterior es ~/Library
       #endif
        return base.getChildFile ("deGuevara").getChildFile ("Drummer").getChildFile ("license.txt");
    }

private:

    void load()
    {
        if (file().existsAsFile())
            current = verify (file().loadFileAsString(), publicKey());
    }

    std::optional<License> current;
};
} // namespace licensing
