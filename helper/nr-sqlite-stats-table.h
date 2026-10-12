// Copyright (c) 2020 Centre Tecnologic de Telecomunicacions de Catalunya (CTTC)
//
// SPDX-License-Identifier: GPL-2.0-only AND NIST-Software

#ifndef NR_SQLITE_STATS_TABLE_H
#define NR_SQLITE_STATS_TABLE_H

#include "ns3/abort.h"
#include "ns3/rng-seed-manager.h"
#include "ns3/sqlite-output.h"

#include <cstddef>
#include <string>
#include <vector>

namespace ns3
{

/**
 * @ingroup helper
 * @brief Base class for stats helpers that store trace rows in an SQLite table
 *
 * The table holds the columns passed to InitializeTable(), followed by two
 * INTEGER columns, SEED and RUN, which hold the RngSeedManager seed and run
 * number of the simulation. When the table is initialized, any rows with the
 * same seed and run number, left by an earlier simulation, are deleted.
 *
 * Rows are cached and written to the database in a single transaction when
 * the cache exceeds about 1 MB, and when EmptyCache() is called. The cache is
 * not written automatically on destruction, so EmptyCache() must be called
 * before the end of the simulation.
 *
 * A subclass provides the column definitions to InitializeTable(), adds rows
 * with CacheRow(), and binds the values of a row to an INSERT statement in
 * BindRow().
 *
 * @tparam Row the type of a cached row
 */
template <typename Row>
class NrSqliteStatsTable
{
  public:
    virtual ~NrSqliteStatsTable() = default;

    /**
     * @brief Write the cached rows to the database, emptying the cache.
     */
    void EmptyCache();

  protected:
    /**
     * @brief Create the table if it does not exist, and delete its rows that
     *        have the current seed and run number.
     *
     * The database must remain valid for the lifetime of this object.
     *
     * @param db the database
     * @param tableName the name of the table
     * @param columns the column definitions, such as "timeMs DOUBLE NOT NULL",
     *        excluding the SEED and RUN columns that are appended to them
     */
    void InitializeTable(SQLiteOutput* db,
                         const std::string& tableName,
                         const std::vector<std::string>& columns);

    /**
     * @brief Add a row to the cache, writing the cache to the database if it
     *        exceeds about 1 MB.
     *
     * @param row the row
     */
    void CacheRow(const Row& row);

    /**
     * @brief Bind a value to a parameter of a statement, aborting on failure.
     *
     * @tparam T the type of the value; one of the types supported by
     *         SQLiteOutput::Bind()
     * @param stmt the statement
     * @param pos the position (starting from 1) of the parameter
     * @param value the value
     */
    template <typename T>
    void Bind(sqlite3_stmt* stmt, int pos, const T& value) const;

    /**
     * @brief Bind the values of a row to an INSERT statement.
     *
     * Implementations bind one value to each of the parameters 1 to N, where N
     * is the number of columns passed to InitializeTable(), using Bind(). The
     * SEED and RUN parameters are bound by this class.
     *
     * The statement is executed after this method returns, and
     * SQLiteOutput::Bind() does not copy strings, so a bound string must be a
     * member of the row rather than a temporary.
     *
     * @param stmt the INSERT statement
     * @param row the row
     */
    virtual void BindRow(sqlite3_stmt* stmt, const Row& row) const = 0;

  private:
    /**
     * @brief Write the cached rows to the database in a single transaction,
     *        emptying the cache.
     */
    void WriteCache();

    /// Cache size, in bytes, above which the cache is written to the database
    static constexpr std::size_t MAX_CACHE_BYTES{1000000};

    SQLiteOutput* m_db{nullptr}; //!< Database
    std::string m_insertSql;     //!< INSERT statement for one row
    int m_numColumns{0};         //!< Number of columns, excluding SEED and RUN
    std::vector<Row> m_cache;    //!< Rows not yet written to the database
};

template <typename Row>
void
NrSqliteStatsTable<Row>::EmptyCache()
{
    WriteCache();
}

template <typename Row>
void
NrSqliteStatsTable<Row>::InitializeTable(SQLiteOutput* db,
                                         const std::string& tableName,
                                         const std::vector<std::string>& columns)
{
    NS_ABORT_MSG_IF(db == nullptr, "Invalid database");
    NS_ABORT_MSG_IF(columns.empty(), "No columns for table " << tableName);
    m_db = db;
    m_numColumns = static_cast<int>(columns.size());

    std::string create = "CREATE TABLE IF NOT EXISTS " + tableName + " (";
    for (const auto& column : columns)
    {
        create += column + ",";
    }
    create += "SEED INTEGER NOT NULL,RUN INTEGER NOT NULL);";
    NS_ABORT_UNLESS(m_db->SpinExec(create));

    sqlite3_stmt* stmt;
    NS_ABORT_UNLESS(
        m_db->SpinPrepare(&stmt, "DELETE FROM \"" + tableName + "\" WHERE SEED = ? AND RUN = ?;"));
    Bind(stmt, 1, RngSeedManager::GetSeed());
    Bind(stmt, 2, static_cast<uint32_t>(RngSeedManager::GetRun()));
    NS_ABORT_UNLESS(m_db->SpinExec(stmt));

    m_insertSql = "INSERT INTO " + tableName + " VALUES (?";
    for (int i = 1; i < m_numColumns + 2; ++i)
    {
        m_insertSql += ",?";
    }
    m_insertSql += ");";
}

template <typename Row>
void
NrSqliteStatsTable<Row>::CacheRow(const Row& row)
{
    m_cache.push_back(row);
    if (m_cache.size() * sizeof(Row) > MAX_CACHE_BYTES)
    {
        WriteCache();
    }
}

template <typename Row>
template <typename T>
void
NrSqliteStatsTable<Row>::Bind(sqlite3_stmt* stmt, int pos, const T& value) const
{
    NS_ABORT_MSG_UNLESS(m_db->Bind(stmt, pos, value), "Failed to bind parameter " << pos);
}

template <typename Row>
void
NrSqliteStatsTable<Row>::WriteCache()
{
    NS_ABORT_MSG_IF(m_db == nullptr, "InitializeTable() was not called");
    NS_ABORT_UNLESS(m_db->SpinExec("BEGIN TRANSACTION;"));
    for (const auto& row : m_cache)
    {
        sqlite3_stmt* stmt;
        NS_ABORT_UNLESS(m_db->SpinPrepare(&stmt, m_insertSql));
        BindRow(stmt, row);
        Bind(stmt, m_numColumns + 1, RngSeedManager::GetSeed());
        Bind(stmt, m_numColumns + 2, static_cast<uint32_t>(RngSeedManager::GetRun()));
        NS_ABORT_UNLESS(m_db->SpinExec(stmt));
    }
    m_cache.clear();
    NS_ABORT_UNLESS(m_db->SpinExec("END TRANSACTION;"));
}

} // namespace ns3

#endif // NR_SQLITE_STATS_TABLE_H
