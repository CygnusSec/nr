// SPDX-FileCopyrightText: NIST contributions are not subject to US copyright
//
// SPDX-License-Identifier: NIST-Software

#include "ns3/nr-sqlite-stats-table.h"
#include "ns3/rng-seed-manager.h"
#include "ns3/sqlite-output.h"
#include "ns3/test.h"

#include <cstdio>
#include <string>
#include <vector>

/**
 * @file nr-test-sqlite-stats-table.cc
 * @ingroup test
 * @brief Unit test for NrSqliteStatsTable
 */

namespace ns3
{

/**
 * @ingroup test
 * @brief A row of the table written by NrSqliteStatsTableTestTable
 */
struct NrSqliteStatsTableTestRow
{
    uint32_t id;  ///< Row identifier
    double value; ///< Row value
};

/**
 * @ingroup test
 * @brief Two-column stats table used by NrSqliteStatsTableTestCase
 */
class NrSqliteStatsTableTestTable : public NrSqliteStatsTable<NrSqliteStatsTableTestRow>
{
  public:
    /**
     * @brief Initialize the table
     * @param db the database
     * @param tableName the name of the table
     */
    void SetDb(SQLiteOutput* db, const std::string& tableName)
    {
        InitializeTable(db, tableName, {"id INTEGER NOT NULL", "value DOUBLE NOT NULL"});
    }

    /**
     * @brief Add a row
     * @param id the row identifier
     * @param value the row value
     */
    void Save(uint32_t id, double value)
    {
        CacheRow({id, value});
    }

  private:
    void BindRow(sqlite3_stmt* stmt, const NrSqliteStatsTableTestRow& row) const override
    {
        Bind(stmt, 1, row.id);
        Bind(stmt, 2, row.value);
    }
};

/**
 * @ingroup test
 * @brief Check table creation, row writing, cache flushing and the deletion of
 *        rows with the same seed and run number in NrSqliteStatsTable
 */
class NrSqliteStatsTableTestCase : public TestCase
{
  public:
    NrSqliteStatsTableTestCase()
        : TestCase("NrSqliteStatsTable writes, flushes and replaces rows")
    {
    }

  private:
    void DoRun() override;

    /**
     * @brief Count the rows of a table
     * @param db the database
     * @param tableName the name of the table
     * @return the number of rows
     */
    int CountRows(const SQLiteOutput& db, const std::string& tableName);
};

int
NrSqliteStatsTableTestCase::CountRows(const SQLiteOutput& db, const std::string& tableName)
{
    sqlite3_stmt* stmt;
    NS_ABORT_UNLESS(db.SpinPrepare(&stmt, "SELECT COUNT(*) FROM " + tableName + ";"));
    NS_ABORT_UNLESS(SQLiteOutput::SpinStep(stmt) == SQLITE_ROW);
    int count = db.RetrieveColumn<int>(stmt, 0);
    SQLiteOutput::SpinFinalize(stmt);
    return count;
}

void
NrSqliteStatsTableTestCase::DoRun()
{
    const std::string dbPath = CreateTempDirFilename("nr-sqlite-stats-table-test.db");
    std::remove(dbPath.c_str());
    const std::string tableName = "test";
    const uint32_t seed = RngSeedManager::GetSeed();
    const auto run = static_cast<uint32_t>(RngSeedManager::GetRun());

    {
        SQLiteOutput db(dbPath);

        NrSqliteStatsTableTestTable table;
        table.SetDb(&db, tableName);
        const std::vector<NrSqliteStatsTableTestRow> rows = {{1, 1.5}, {2, 2.5}};
        for (const auto& row : rows)
        {
            table.Save(row.id, row.value);
        }
        NS_TEST_ASSERT_MSG_EQ(CountRows(db, tableName), 0, "Rows were written before EmptyCache()");
        table.EmptyCache();
        NS_TEST_ASSERT_MSG_EQ(CountRows(db, tableName),
                              2,
                              "EmptyCache() did not write the cached rows");

        sqlite3_stmt* stmt;
        NS_TEST_ASSERT_MSG_EQ(
            db.SpinPrepare(&stmt, "SELECT id, value, SEED, RUN FROM test ORDER BY id;"),
            true,
            "Failed to prepare SELECT");
        for (const auto& row : rows)
        {
            NS_TEST_ASSERT_MSG_EQ(SQLiteOutput::SpinStep(stmt), SQLITE_ROW, "Missing row");
            NS_TEST_ASSERT_MSG_EQ(db.RetrieveColumn<uint32_t>(stmt, 0), row.id, "Wrong id");
            NS_TEST_ASSERT_MSG_EQ_TOL(db.RetrieveColumn<double>(stmt, 1),
                                      row.value,
                                      1e-9,
                                      "Wrong value");
            NS_TEST_ASSERT_MSG_EQ(db.RetrieveColumn<uint32_t>(stmt, 2), seed, "Wrong SEED");
            NS_TEST_ASSERT_MSG_EQ(db.RetrieveColumn<uint32_t>(stmt, 3), run, "Wrong RUN");
        }
        NS_TEST_ASSERT_MSG_EQ(SQLiteOutput::SpinStep(stmt), SQLITE_DONE, "Unexpected extra row");
        SQLiteOutput::SpinFinalize(stmt);

        // A row from another run must survive the initialization of a new
        // table with the same name, while the rows of this run are deleted.
        NS_TEST_ASSERT_MSG_EQ(db.SpinExec("INSERT INTO test VALUES (3, 3.5, " +
                                          std::to_string(seed) + ", " + std::to_string(run + 1) +
                                          ");"),
                              true,
                              "Failed to insert a row from another run");
        NrSqliteStatsTableTestTable replacement;
        replacement.SetDb(&db, tableName);
        NS_TEST_ASSERT_MSG_EQ(CountRows(db, tableName),
                              1,
                              "Rows with the same seed and run were not deleted");

        // The cache is written without EmptyCache() once it exceeds 1 MB.
        const auto numRows = static_cast<uint32_t>(1000000 / sizeof(NrSqliteStatsTableTestRow) + 1);
        for (uint32_t i = 0; i < numRows; ++i)
        {
            replacement.Save(100 + i, 0.0);
        }
        NS_TEST_ASSERT_MSG_EQ(CountRows(db, tableName),
                              static_cast<int>(numRows) + 1,
                              "A full cache was not written to the database");
    }

    std::remove(dbPath.c_str());
}

/**
 * @ingroup test
 * @brief Test suite for NrSqliteStatsTable
 */
class NrSqliteStatsTableTestSuite : public TestSuite
{
  public:
    NrSqliteStatsTableTestSuite()
        : TestSuite("nr-sqlite-stats-table", Type::UNIT)
    {
        AddTestCase(new NrSqliteStatsTableTestCase, Duration::QUICK);
    }
};

/// Static instance of the test suite
static NrSqliteStatsTableTestSuite g_nrSqliteStatsTableTestSuite;

} // namespace ns3
