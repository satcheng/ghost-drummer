# Ghost Drummer — Visual Design Brief

## Objetivo
Refinar exclusivamente la identidad visual de la interfaz existente. Ghost Drummer debe sentirse como un instrumento musical digital independiente: 60% Teenage Engineering (personalidad industrial, geometría, tipografía) y 40% Ableton Push (sobriedad, legibilidad y color funcional). No seguir la estética de Elektron ni la de un dashboard SaaS genérico.

## Restricciones obligatorias
- Inspeccionar primero el código y la interfaz actual. La implementación existente es la fuente de verdad funcional.
- No añadir, eliminar ni alterar funcionalidades, navegación, controles, estados, textos funcionales o flujos de usuario.
- No inventar paneles de IA, gestión de proyectos, transporte, exportación WAV, menús laterales u otras prestaciones.
- No modificar lógica de audio, MIDI, sidechain, agente, algoritmos, modelos de datos, APIs, contratos, arquitectura ni comportamiento de eventos.
- Claude se ocupa de GitHub y CI/CD: no modificar workflows, pipelines, scripts de publicación ni configuración de infraestructura. No hacer commit, push ni merge sin autorización.
- Revisar git status y diff antes de editar. Preservar todos los cambios existentes; no hacer reset, stash, checkout destructivo ni revertir trabajo ajeno. Si hay archivos compartidos con cambios de Claude, coordinar antes de editarlos.
- Mantener la tecnología UI y patrones existentes; evitar dependencias nuevas salvo aprobación.

## Identidad: Ghost Signal (opción 1 elegida)
Símbolo plano monocromático: fantasma geométrico con cabeza semicircular, laterales rectos, base en zigzag con tres puntas y tres barras verticales negativas de audio (la central más alta). Sin ojos adicionales, círculo exterior, robot, tambor, sombras ni degradados. Color crema sobre carbón. Mantener una silueta clara a tamaños pequeños. Usar SVG o dibujo vectorial nativo según el stack. El SVG siguiente es una aproximación reproducible, no un activo vectorial final validado.

```svg
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">
  <path fill="currentColor" fill-rule="evenodd" d="M8 56V28a24 24 0 0 1 48 0v28L44 46 32 56 20 46 8 56Z M18 28a3 3 0 0 1 6 0v10a3 3 0 0 1-6 0Z M29 19a3 3 0 0 1 6 0v25a3 3 0 0 1-6 0Z M40 28a3 3 0 0 1 6 0v10a3 3 0 0 1-6 0Z"/>
</svg>
```

## Tokens visuales
| Token | Valor | Uso |
|---|---|---|
| Background | #111214 | Fondo |
| Surface | #24272B | Superficie secundaria |
| Border | #42454A | Separadores |
| Grid | #2B2D31 | Retícula temporal |
| Primary text | #EAE8E3 | Texto y marca |
| Secondary text | #A4A6A9 | Metadatos |
| Accent | #FF6B21 | Acción principal, energía, cambios del agente |
| Signal | #58BDB5 | Audio y bombo |
| Neutral MIDI | #85888C | Platos |

Tipografía objetivo: Space Grotesk (marca, títulos y acciones, peso 500–700) e IBM Plex Mono (BPM, duración, compases, estados y etiquetas técnicas, peso 400–500, cifras tabulares). Si no están disponibles en el stack, utilizar equivalentes existentes y comunicar la limitación; no asumir que es posible cargar fuentes remotas. Mantener legibilidad a tamaños de ventana reales. Mayúsculas selectivas para etiquetas técnicas, no para párrafos ni indiscriminadamente.

## Composición
- Retícula de 4 px, radios de 2–6 px, líneas finas de 1 px.
- Superficies planas, sin texturas, brillos, sombras volumétricas ni degradados decorativos.
- Reducir el efecto de tarjetas anidadas; preferir separadores y superficies continuas.
- Marca contundente, pero sin competir con el contenido musical.
- Acción MIDI naranja, rectangular y claramente identificable. Mantener el comportamiento de arrastre actual.
- Mantener las dimensiones y restricciones de la ventana existentes; no sacrificar densidad de información.

## Aplicación a la pantalla actual
Preservar la estructura y orden existentes: cabecera con marca, kit, estado de escucha y arrastre MIDI; bloque Sidechain con metadatos y leyenda; secciones; toma; energía; crash/toms; platos; caja; bombo; pie del agente con conexión y último cambio. Si el código actual ha evolucionado, preservar también sus funcionalidades reales.
- Alinear las pistas y secciones con una retícula temporal compartida, sutil, usando la escala y coordenadas temporales reales existentes. No alterar los datos ni su correspondencia temporal. No añadir controles nuevos.
- Forma de onda: líneas finas turquesa; mantener toda la información actual.
- Energía: barras naranjas con geometría compacta, respetando valores reales.
- Eventos MIDI: bloques rectangulares de aspecto modular, conservando posición, duración y semántica de cada evento. No sustituir datos por patrones ficticios.
- Agente: pie discreto, estado legible y último cambio destacado sin simular estados nuevos.
- Mantener textos en español donde ya lo estén. Las capturas conceptuales no son fuente de datos.

## Ejecución y aceptación
1. Inspeccionar stack, archivos de UI, estilos, recursos, instrucciones del repositorio y cambios pendientes.
2. Identificar cambios exclusivamente visuales y aplicarlos de forma localizada. Reutilizar tokens/componentes existentes cuando sea posible.
3. Ejecutar validaciones locales disponibles sin modificar CI ni interferir con otros procesos. Si no es posible ejecutar la app o capturar pantalla, indicarlo.
4. Revisar el diff final: ningún cambio funcional ni en CI/CD; conservar cambios ajenos.
5. Entregar resumen de archivos modificados, decisiones, limitaciones y validaciones realizadas. No afirmar haber validado visualmente aquello que no se ha podido ejecutar.

Criterio final: misma aplicación, mismas capacidades, mismos datos; una identidad visual más reconocible, precisa y musical.
