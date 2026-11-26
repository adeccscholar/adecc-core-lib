// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once
#include "database.h"
#include "database_test_dialects.h"
#include "uuid_test.h"
#include <optional>
#include <ostream>
#include <print>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace adecc::test {
   /** \brief Exercises UUID values and generated identities using the logical database.
   \tparam db_ty Logical database.
   \param db Connected database.
   \param os Test report.
   \param aDialect Database dialect.
   \throw std::runtime_error Failed roundtrip.
   */
   template<adecc::db::logical_database_type db_ty>
   void RunUuidTests(db_ty& db, std::ostream& os, database_dialect aDialect) {
      if(aDialect == database_dialect::sqlite) return;
      std::string const strDrop = aDialect == database_dialect::sql_server
         ? "IF OBJECT_ID('Test_Db_Uuid', 'U') IS NOT NULL DROP TABLE Test_Db_Uuid"
         : "DROP TABLE IF EXISTS Test_Db_Uuid";
      std::string const strType = aDialect == database_dialect::sql_server ? "uniqueidentifier" : "uuid";
      std::string const strDefault = aDialect == database_dialect::sql_server ? "NEWID()"
         : aDialect == database_dialect::postgresql ? "gen_random_uuid()" : "(UUID())";
      db.ExecuteCommand(strDrop);
      db.ExecuteCommand("CREATE TABLE Test_Db_Uuid (Id " + strType +
         " NOT NULL PRIMARY KEY DEFAULT " + strDefault + ", Marker int NOT NULL, OtherId " +
         strType + " NULL)");
      try {
         using row_ty = std::tuple<adecc::uuid,int,std::optional<adecc::uuid>>;
         using role = adecc::db_output_param_role;
         adecc::uuid const aKnown{"550e8400-e29b-41d4-a716-446655440000"};
         std::vector<row_ty> vecInput{{{},1,aKnown},{{},2,std::nullopt},{{},3,adecc::uuid{}}};
         auto aRange = db.template MakeOutputRange<adecc::uuid,int,std::optional<adecc::uuid>>(
            "INSERT INTO Test_Db_Uuid (Marker, OtherId) VALUES (:Marker, :OtherId)",
            {{"Id",role::identity},{"Marker",role::needed_value},{"OtherId",role::needed_value}});
         std::vector<row_ty> vecActual;
         for(auto const& aRow : aRange(vecInput)) {
            if(std::get<0>(aRow).IsNil()) throw std::runtime_error{"UUID identity not returned"};
            vecActual.push_back(aRow);
            }
         if(vecActual.size()!=vecInput.size() ||
            std::get<0>(vecActual[0])==std::get<0>(vecActual[1]))
            throw std::runtime_error{"UUID identity cardinality or uniqueness mismatch"};
         auto aSink = db.template MakeOutputSink<adecc::uuid,int>(
            "UPDATE Test_Db_Uuid SET Marker = :Marker WHERE Id = :Id",
            {{"Id",role::key},{"Marker",role::needed_value}});
         aSink(std::vector<std::tuple<adecc::uuid,int>>{{std::get<0>(vecActual[0]),10}});
         std::size_t uIndex{};
         for(auto const& aRow : db.template Execute<adecc::uuid,std::string,int,std::optional<adecc::uuid>>(
            "SELECT Id, Id AS IdText, Marker, OtherId FROM Test_Db_Uuid ORDER BY CASE WHEN Marker=10 THEN 1 ELSE Marker END")) {
            if(uIndex>=vecActual.size() ||
               std::get<0>(aRow)!=std::get<0>(vecActual[uIndex]) ||
               adecc::uuid{std::get<1>(aRow)}!=std::get<0>(aRow) ||
               std::get<2>(aRow)!=(uIndex==0?10:static_cast<int>(uIndex+1)) ||
               std::get<3>(aRow)!=std::get<2>(vecInput[uIndex]))
               throw std::runtime_error{"UUID roundtrip mismatch"};
            ++uIndex;
            }
         if(uIndex!=vecActual.size()) throw std::runtime_error{"UUID SELECT row count mismatch"};
         }
      catch (...) {
         try { db.ExecuteCommand(strDrop); } catch (...) {}
         throw;
         }
      db.ExecuteCommand(strDrop);
      std::println(os,"UUID roundtrip and generated identity PASS ({})",DialectName(aDialect));
      }
   }
