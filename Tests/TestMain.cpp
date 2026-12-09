#include <juce_core/juce_core.h>
#include "i18n/Strings.h"

// Ejecuta todos los juce::UnitTest registrados. Sale con 1 si alguno falla.
int main()
{
    i18n::setLanguage ("en"); // los mensajes no dependen del idioma de la máquina
    juce::UnitTestRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory ("GhostDrummer");

    int failures = 0;
    for (int i = 0; i < runner.getNumResults(); ++i)
        failures += runner.getResult (i)->failures;

    std::cout << (failures == 0 ? "OK" : "FALLOS: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
