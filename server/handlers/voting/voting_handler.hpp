#pragma once

#include <cstddef>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "../client_handler.hpp"

using VoteMap = std::map<std::string, std::vector<int>>;

struct RankingEntry {
  std::string nickname;
  int points;
  double answerTime;
};

std::size_t calculateMaxVotesPerPlayer(
    const std::vector<std::vector<std::string>> &messages);


bool collectVotes(int clientId, std::string &accumulatedText,
                  Gamestate &gameState,
                  const std::vector<std::string> &categories,
                  std::size_t maxVotes,
                  VoteMap &voteScores,
                  std::mutex &voteMutex);

// Zwraca ranking posortowany malejaco po punktach (przy remisie: krotszy czas)
std::vector<RankingEntry> calculateAndDisplayRanking(
    const std::vector<std::vector<std::string>> &messages,
    const VoteMap &voteScores, const std::vector<Player> &players,
    const std::vector<std::string> &categories);
