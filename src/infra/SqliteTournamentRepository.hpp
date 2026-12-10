#pragma once

#include <QString>

#include "core/TournamentService.hpp"

namespace babyfoot::infra {

class SqliteTournamentRepository final : public babyfoot::core::ITournamentRepository {
public:
    explicit SqliteTournamentRepository(QString databasePath);

    bool initialize() override;
    bool create(babyfoot::core::TournamentState& state, QString& error) override;
    bool load(int tournamentId, babyfoot::core::TournamentState& state,
              QString& error) override;
    bool persist(const babyfoot::core::TournamentState& state,
                 QString& error) override;
    bool abandon(int tournamentId, QString& error) override;

private:
    QString databasePath_;
};

} // namespace babyfoot::infra