#include "licensing/License.h"

class LicenseTests : public juce::UnitTest
{
public:
    LicenseTests() : juce::UnitTest ("Licencias", "deGuevara") {}

    void runTest() override
    {
        juce::RSAKey pub, priv, otherPub, otherPriv;
        juce::RSAKey::createKeyPair (pub, priv, 512);
        juce::RSAKey::createKeyPair (otherPub, otherPriv, 512);
        const licensing::License l { "alguien@example.com", licensing::productId, "2026-11-19" };

        beginTest ("Una licencia firmada se valida");
        const auto key = licensing::sign (l, priv);
        auto v = licensing::verify (key, pub);
        expect (v.has_value());
        if (v)
            expectEquals (v->email, l.email);

        beginTest ("Con espacios y saltos de línea al pegarla también");
        expect (licensing::verify ("  " + key.substring (0, 20) + "\n" + key.substring (20) + " ", pub).has_value());

        beginTest ("Firmada con otra clave no vale");
        expect (! licensing::verify (licensing::sign (l, otherPriv), pub).has_value());

        beginTest ("Cambiar el email invalida la firma");
        const auto forged = "DG1-" + juce::Base64::toBase64 ("pirata@example.com|" + juce::String (licensing::productId) + "|2026-11-19")
                          + key.fromFirstOccurrenceOf (".", true, false);
        expect (! licensing::verify (forged, pub).has_value());

        beginTest ("Otro producto no vale");
        expect (! licensing::verify (licensing::sign ({ l.email, "otro-producto", l.issued }, priv), pub).has_value());

        beginTest ("Basura no vale");
        for (auto junk : { "", "DG1-", "DG1-abc.def", "hola", "DG1-.0" })
            expect (! licensing::verify (junk, pub).has_value(), junk);
    }
};

static LicenseTests licenseTests;
