# UUID value and database integration

The UUID value type is independent of all database backends. Include
`adecc/cpp_core/uuid.h` for the standalone type or `value_types.h` for
database values, parameters and conversions. PostgreSQL, SQL Server ODBC,
MariaDB and FireDAC use canonical UUID text at their transport boundaries.
SQL NULL remains distinct from the Nil UUID.

For PostgreSQL, the typed output identity path supports UUIDs returned by
INSERT ... RETURNING. SQL Server ODBC, MariaDB and FireDAC generated identity
paths retain their existing numeric auto-increment contracts; use an explicit
result query or backend-specific RETURNING/OUTPUT for generated UUIDs.
The native MariaDB UUID column must be tested with the deployed Connector/C,
including its result metadata and binary flag behavior.

Include uuid_test.h in a C++23 test translation unit for compile-time checks.
Native integration checks must cover non-null and null parameters, Nil and
ordinary values, string and typed reads, invalid text and PostgreSQL RETURNING.
