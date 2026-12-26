#pragma once

#include <cstddef>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "../client_handler.hpp"

using VoteMap = std::map<std::string, std::vector<int>>;

std::size_t calculateMaxVotesPerPlayer(
    const std::vector<std::vector<std::string>> &messages);

bool collectVotes(int clientId, std::string &accumulatedText,
                  Gamestate &gameState,
                  const std::vector<std::string> &categories,
                  std::size_t maxVotes,
                  VoteMap &voteScores,
                  std::mutex &voteMutex);

void calculateAndDisplayRanking(
    const std::vector<std::vector<std::string>> &messages,
    const VoteMap &voteScores, const std::vector<Player> &players,
    const std::vector<std::string> &categories);
