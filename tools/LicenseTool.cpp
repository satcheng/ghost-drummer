// Genera el par de claves y firma licencias.
//
//   LicenseTool keygen <fichero clave privada>   -> crea la clave y escribe la pública en pantalla
//   LicenseTool sign <fichero clave privada> <email> [AAAA-MM-DD] [--publica <fichero clave pública>]
//     (--publica: comprueba con otra clave pública, p. ej. para licencias de prueba con claves de prueba)
//   LicenseTool verify <licencia>
//
// La clave privada NO va al repo: guárdala en el llavero o gestor de contraseñas.
#include <juce_cryptography/juce_cryptography.h>
#include "licensing/License.h"

int main (int argc, char* argv[])
{
    const juce::String cmd = argc > 1 ? argv[1] : "";
    const auto cwd = juce::File::getCurrentWorkingDirectory();

    if (cmd == "keygen" && argc == 3)
    {
        auto out = cwd.getChildFile (argv[2]);
        if (out.exists())
        {
            std::cerr << "Ya existe " << out.getFullPathName() << ", no lo piso\n";
            return 1;
        }
        juce::RSAKey pub, priv;
        juce::RSAKey::createKeyPair (pub, priv, 1024);
        out.replaceWithText (priv.toString());
        out.setReadOnly (true);
        std::cout << "Clave privada en " << out.getFullPathName() << "\n"
                  << "Clave pública (para DG_LICENSE_PUBLIC_KEY en CMakeLists.txt):\n" << pub.toString() << "\n";
        return 0;
    }

    if (cmd == "sign" && argc >= 4)
    {
        juce::RSAKey priv (cwd.getChildFile (argv[2]).loadFileAsString().trim());
        if (! priv.isValid())
        {
            std::cerr << "Clave privada no válida\n";
            return 1;
        }
        juce::StringArray args;
        for (int i = 4; i < argc; ++i)
            args.add (argv[i]);
        auto pub = licensing::publicKey();
        if (const int at = args.indexOf ("--publica"); at >= 0 && at + 1 < args.size())
        {
            pub = juce::RSAKey (cwd.getChildFile (args[at + 1]).loadFileAsString().trim());
            args.removeRange (at, 2);
        }
        licensing::License l { juce::String::fromUTF8 (argv[3]), licensing::productId,
                               args.isEmpty() ? juce::Time::getCurrentTime().formatted ("%Y-%m-%d") : args[0] };
        auto key = licensing::sign (l, priv);
        if (! licensing::verify (key, pub))
        {
            std::cerr << "La licencia no se valida con la clave pública compilada: ¿clave privada equivocada?\n";
            return 1;
        }
        std::cout << key << "\n";
        return 0;
    }

    if (cmd == "verify" && argc == 3)
    {
        auto l = licensing::verify (argv[2], licensing::publicKey());
        std::cout << (l ? "Válida: " + l->email + " (" + l->issued + ")" : juce::String ("No válida")) << "\n";
        return l ? 0 : 1;
    }

    std::cerr << "Uso: LicenseTool keygen <privada> | sign <privada> <email> [fecha] | verify <licencia>\n";
    return 1;
}
