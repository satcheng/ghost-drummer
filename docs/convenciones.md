# Convenciones de desarrollo

Reglas comunes a todos los proyectos de esta carpeta. Lo específico de cada
proyecto va en su propio CLAUDE.md, que manda sobre este si se contradicen.

Prioridad: simple. Nada de capas, abstracciones ni funcionalidades "por si
acaso".

## Tipo de proyecto

El CLAUDE.md de cada proyecto dice en una línea de qué tipo es:

- **Prototipo**: prácticas, landings, pruebas de concepto. Carpetas por
  feature, sin capas ni puertos, sin API pública. Tests solo si hay lógica.
  Se aplican el resto de secciones salvo Arquitectura y API primero.
- **Producto**: algo con usuarios reales o clientes. Se aplica todo este
  documento.

Si un prototipo pasa a ser producto, se cambia el tipo y se adapta.

## Idioma

- Código, identificadores y mensajes de commit en inglés.
- Commits con Conventional Commits: `feat:`, `fix:`, `docs:`, `refactor:`,
  `chore:`, `test:`.
- Documentación (README, CLAUDE.md) y comentarios en español.

## Stack por defecto

Si el proyecto no dice otra cosa:

- **Solo frontend:** Vite + React + TypeScript.
- **App con backend:** Next.js (App Router) + TypeScript + Tailwind +
  componentes shadcn/ui (Radix). Supabase para base de datos y auth. Stripe
  para pagos.
- Los productos nuevos parten de `../my-boilerplate`. Todavía no cumple todo
  este documento: lo pendiente está en sus issues de GitHub.
- Usar el linter que ya tenga el proyecto.
- Preguntar antes de añadir una dependencia nueva.

## Arquitectura (producto)

Monolito modular con puertos y adaptadores: un solo despliegue, pero cada
módulo se puede extraer si crece en carga, y la infraestructura se puede
cambiar sin tocar el negocio.

### Módulos

- Un módulo por área de negocio en `modules/<módulo>/`:
  - `index.ts`: API pública, lo único que se importa desde fuera.
  - `contracts.ts`: esquemas Zod y DTO de entrada y salida.
  - `domain/`: reglas y tipos de negocio.
  - `application/`: un archivo por caso de uso (`create-group.ts`), que
    recibe sus puertos y devuelve un DTO.
  - `ports.ts`: interfaces de lo que el módulo necesita de fuera.
  - `infra/`: adaptadores (base de datos, pagos, email, IA...).
  - `ui/`: componentes del módulo.
- Las rutas (`app/`) son finas: leen la petición, llaman al módulo y
  responden.
- Cada módulo es dueño de sus tablas (su propio esquema de Postgres). Ningún
  módulo lee ni escribe las tablas de otro: usa su API pública.
- Efectos secundarios entre módulos con eventos, no con llamadas directas.

### Infraestructura separada del negocio

- `domain/` y `application/` no importan framework ni SDKs (Next.js,
  Supabase, Stripe...). Lo que necesitan de fuera lo piden por un puerto.
- Puertos y adaptadores se conectan en el `index.ts` del módulo, con
  funciones normales y sin contenedor de inyección de dependencias.
- Cambiar de proveedor (por ejemplo, de base de datos) solo obliga a tocar
  `infra/`.
- Puertos solo para lo que puede cambiar: base de datos, pagos, email, IA,
  almacenamiento. No se abstraen el framework ni la UI.
- Repositorios con métodos de negocio (`findActiveByAcademy`), no genéricos.
- Las lecturas simples pueden ir directas a un adaptador de lectura, sin
  pasar por el dominio.

### Escalar

- Para extraer un módulo con mucha carga: se despliega aparte y su
  `index.ts` pasa a llamarlo por HTTP o cola, con las mismas funciones. Los
  eventos en memoria pasan a ser una cola.
- Cualquier trabajo que tarde más de unos segundos (IA, procesar ficheros,
  generar documentos) va a una tarea en segundo plano, no en la petición.

## API primero (producto)

La API REST es el contrato del producto. La web es un cliente más; las apps
móviles y los terceros usan la misma API.

- Todo caso de uso que use la web está expuesto también en `/api/v1/`.
- El contrato (`contracts.ts`) genera OpenAPI y el cliente tipado. No se
  escriben tipos de la API a mano.
- La web puede llamar al módulo directamente (Server Components y Server
  Actions) en vez de por HTTP, pero siempre con el mismo caso de uso y el
  mismo contrato.
- Puntos de entrada finos: validar con el contrato, llamar al caso de uso,
  devolver DTO. Nunca filas de la base de datos ni entidades del dominio.
- Auth: cookie para la web y token Bearer para el resto. Las rutas de la API
  aceptan ambos.
- Compatibilidad: en `v1` solo se añade (campos opcionales, endpoints
  nuevos). Un cambio incompatible va a `v2`, y `v1` sigue funcionando.
- Errores con formato único y código legible por máquina. Listados con
  paginación por cursor. `Idempotency-Key` en operaciones sensibles.
- El back solo corre en servidor (`server-only` en el `index.ts` del módulo).
  Ninguna regla de negocio en componentes, salvo validar formularios con el
  esquema del contrato.

## Rendimiento

- Medir antes de optimizar.
- Objetivos: LCP < 2,5 s, INP < 200 ms, CLS < 0,1 en móvil. API: p95 < 300 ms
  en endpoints normales.
- Server Components por defecto; `"use client"` solo donde haya interacción.
  Vigilar el JavaScript que llega al cliente.
- Consultas independientes en paralelo (`Promise.all`). Sin N+1: si un bucle
  hace consultas, se reescribe.
- Todo filtro u orden frecuente en la base de datos tiene su índice.
  Listados siempre paginados.
- Caché explícita y con invalidación clara; si no está claro cuándo se
  invalida, no se cachea.
- Imágenes optimizadas y con tamaño definido.

## Seguridad

- Nunca confiar en el cliente: todo lo que entra se valida en el punto de
  entrada.
- Autorización en cada caso de uso (quién puede hacer qué sobre qué). RLS
  activado en todas las tablas como segunda barrera.
- Secretos solo en variables de entorno, distintos por entorno, nunca en el
  código ni en variables `NEXT_PUBLIC_*`. Las claves con privilegios (service
  role, claves secretas de pago) solo en el servidor y solo donde hagan falta.
- Webhooks: verificar siempre la firma.
- Ficheros subidos: validar tipo y tamaño, almacenamiento privado, acceso
  con URLs firmadas y caducidad.
- Contenido de usuarios y respuestas de IA son datos no confiables: no se
  ejecutan, se escapan al mostrarlos y no pueden cambiar instrucciones ni
  permisos.
- Datos personales (RGPD): pedir solo los necesarios, nunca en logs, y poder
  exportarlos y borrarlos por usuario.
- Cabeceras de seguridad (CSP, HSTS) y rate limit por usuario en la API.
- Dependencias: revisar avisos de seguridad (`npm audit`, Dependabot) y no
  añadir paquetes sin necesidad.
- Redirecciones a un destino que llega en la petición (`?next=`): solo rutas
  internas o el propio dominio.
- Códigos o tokens en enlaces (invitaciones, accesos): tras `#`, nunca en la
  query, que acaba en los logs y el historial.
- Datos de la petición que acaban dentro de un filtro de consulta (cursores,
  ids): validar su formato antes.
- Cuentas de prueba solo en PRE, con la contraseña en el llavero. Nunca en PRO
  ni escritas en el chat.
- Revisión de seguridad antes de abrir el producto a usuarios reales y tras
  cambios grandes.

## Tests

- Vitest para unitarios e integración; Playwright para E2E.
- La lógica de negocio (`domain/`, `application/`) lleva tests antes de dar
  la tarea por terminada, con adaptadores en memoria.
- Cada bug corregido lleva primero un test que lo reproduce.
- TDD opcional: se usa cuando ayude, no por norma.
- Adaptadores de `infra/`: tests de integración contra la base de datos
  local real, no mocks.
- API: tests de contrato que comprueban que cada endpoint cumple su esquema.
- E2E solo para los flujos críticos (registro, login, pago y el flujo
  principal del producto). Pocos y estables.
- Sin porcentaje de cobertura obligatorio.

## Antes de dar algo por terminado

- `npm run lint`, type-check, tests y `npm run build` sin errores.

## Backlog

- Las tareas y los fallos se apuntan como issues de GitHub (`gh issue list`).
  Los fallos llevan la etiqueta `bug`.

## Ramas y despliegue (Vercel, equipo `satcheng`)

- `main` es PRO y `develop` es PRE, con una URL fija de PRE en Vercel.
- Una rama por issue, creada desde `develop` (`feat/...`, `fix/...`,
  `docs/...`).
- Cada rama entra en `develop` con un PR. Así PRE junta todos los cambios
  pendientes y se pueden revisar a la vez.
- CI en cada PR (GitHub Actions): lint, type-check, tests y build. No se
  fusiona con CI en rojo.
- Para pasar a PRO, fusionar `develop` en `main`. Solo con confirmación
  explícita y después de revisar PRE.
- Nunca hacer commit directamente en `main` ni en `develop`.
- Antes de subir a PRO, mirar qué lleva `develop` (`git log main..develop`) y
  qué migraciones nuevas hay. Mejor agrupar varios cambios por subida que
  subir cada PR por separado.
- Proyecto nuevo en Vercel: el primer despliegue siempre va a Production, así
  que se hace desde `main`.

### Migraciones

- Cada migración nueva lleva fecha posterior a la última de `develop`: si no,
  `supabase db push` la rechaza en los entornos donde ya hay otras aplicadas.
- Se aplican en PRE (y en PRO) antes de fusionar el código que las usa. En
  ese paso, solo cambios que añaden (columnas con valor por defecto, tablas
  nuevas), para que el código anterior siga funcionando.
- Si hay varias pendientes, se aplican todas a la vez y en orden de fecha,
  con un `--dry-run` antes.
- Esquemas nuevos: exponerlos en la API de Supabase después de crearlos, no
  antes.
- Objetivo: que la CI compruebe las fechas en cada PR y aplique `db push` al
  fusionar en `develop` (PRE) y en `main` (PRO).

### Varias sesiones de Claude a la vez

- Cada sesión trabaja en su propia copia del repo (un clon aparte). Nunca se
  cambia de rama en una carpeta que está usando otra sesión.

## Cuando trabaje con gente

- Roles: uno o dos TL revisan, fusionan en `develop` y suben a PRO. El resto
  trabaja en ramas y abre PR. Los TL tienen las cuentas de Supabase, Vercel y
  Stripe; los demás trabajan con Supabase local y sin secretos de la nube.
- Proteger `main` y `develop`: PR obligatorio, aprobación de un TL, CI en
  verde y rama al día con `develop`. En un repo privado hace falta GitHub Pro
  (o un repo público); sin eso es solo un acuerdo, así que antes de cada
  subida a PRO se comprueba que no haya entrado nada sin PR.
- Vercel Hobby no despliega los commits de quien no es del equipo: sus PR no
  tienen vista previa y el check sale en rojo. O se cambia de plan o se
  revisa en PRE después de fusionar.
- Un dueño por módulo y ramas cortas. Antes de pedir revisión, actualizar la
  rama con `develop`, sobre todo si lleva migraciones o toca código común.
- Código común (`lib/`, `components/ui`, `proxy.ts`, `app/layout.tsx`,
  `supabase/config.toml`): cambios en un PR pequeño propio o avisando antes.
  Es donde más conflictos salen.
- Revisión: «Request changes» con los pasos exactos para arreglarlo. Lo que
  no bloquea va a issues.
- Arreglar en la rama de otro: avisarle antes, hacerlo en commits propios,
  explicar en el PR qué se ha cambiado y pedirle que haga `git pull`.

## Listo para colaborar

Cualquier proyecto, aunque lo lleve yo solo, se prepara para que otra
persona pueda entrar en cualquier momento:

- Las convenciones viven dentro del repo: este documento se copia a
  `docs/convenciones.md` y el CLAUDE.md del proyecto lo importa con
  `@docs/convenciones.md`. Los demás no tienen esta carpeta.
- El CLAUDE.md del proyecto dice el tipo, quién lleva cada módulo (aunque sea
  una sola persona) y los comandos.
- Se arranca en local sin secretos de la nube (`npm run setup` con Supabase
  local) y el README dice qué hace falta instalar.
- Desde el primer día: `develop` y `main`, PR con CI, issues y límites entre
  módulos con ESLint.
- Para pasar a colaborativo: invitar al repo, decidir los TL, proteger las
  ramas, revisar el plan de Vercel y repartir los módulos en issues.

## Git

- No hacer commit ni push sin que se pida.
- Antes de la primera operación de Git que cambie el repo en cada sesión,
  preguntar si la gestiono yo o Claude. Si la gestiono yo, Claude me da los
  comandos, explica qué hacen y no ejecuta ninguno que cambie el repo.
