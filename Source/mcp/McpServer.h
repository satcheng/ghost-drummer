#pragma once
#include "control/Controls.h"

// Servidor MCP (JSON-RPC 2.0, un mensaje por línea) sobre control::Controls: lo usa ghost-drummer-mcp,
// el programa que lanza el agente. Sin E/S: recibe una línea y devuelve la respuesta, así se prueba
// sin procesos ni sockets.
//
// Lo que llega del agente es una entrada no fiable: se comprueban tipos y rangos antes de tocar
// nada, y los errores vuelven como texto al agente, nunca como excepción.
namespace mcp
{
inline constexpr const char* protocolVersion = "2025-06-18";

// La respuesta a una línea, o "" si era una notificación (no lleva respuesta)
juce::String handle (control::Controls& controls, const juce::String& line);

// Para los tests y la documentación
juce::var toolList();
juce::String instructions();
} // namespace mcp
