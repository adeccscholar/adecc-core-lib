# BuildEngine library extensions

Reusable implementations requiring external libraries managed by BuildEngine belong
in `adecc/cpp_buildengine_libs`. Standard C++ abstractions remain in
`cpp_core` (foundational) or `cpp_domain` (domain and algorithm components).

Dependency direction: applications -> cpp_buildengine_libs -> cpp_domain / cpp_core.
Neither cpp_core nor cpp_domain may depend on cpp_buildengine_libs or on external
BuildEngine packages. Existing dedicated database and framework adapters retain
their established locations. New general-purpose external-library extensions use
this directory.

Consumers may opt into the header-only CMake component `adecc::buildengine_libs`.
It does not automatically locate or link third-party packages. Each consuming
target explicitly selects the managed packages required by the headers it uses,
using the existing BuildEngine package and runtime-closure contracts.
Do not add an external dependency to the standard C++ components.

Document library dependencies, semantics, ownership, and performance assumptions.
Keep benchmark references and application-specific code in the consumer project.
