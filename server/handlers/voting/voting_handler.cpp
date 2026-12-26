#include "voting_handler.hpp"
#include <chrono>
#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <poll.h>
#include <set>
#include <sstream>

#include "../io/read_line.hpp"

namespace {

bool parseVoteLine(const std::string &line, std::string &outNickname,
                   std::size_t &outCategoryIndex, int &outDelta,
                   std::size_t categoryCount) {
  if (line.rfind("VOTE ", 0) != 0) {
    return false;
  }

  std::stringstream ss(line.substr(5));
  std::string nickPart;
  std::string categoryPart;
  std::string deltaPart;

  if (!std::getline(ss, nickPart, '|') ||
      !std::getline(ss, categoryPart, '|') ||
      !std::getline(ss, deltaPart, '|')) {
    return false;
  }

  if (nickPart.empty()) {
    return false;
  }

  try {
    const unsigned long parsedIndex = std::stoul(categoryPart);
    const int parsedDelta = std::stoi(deltaPart);
    if (parsedIndex >= categoryCount) {
      return false;
    }
    outNickname = nickPart;
    outCategoryIndex = static_cast<std::size_t>(parsedIndex);
    outDelta = std::clamp(parsedDelta, -1, 1);
    return true;
  } catch (...) {
    return false;
  }
}

} // namespace

std::size_t calculateMaxVotesPerPlayer(
    const std::vector<std::vector<std::string>> &messages) {
  std::size_t maxVotes = 0;
  for (const auto &entry : messages) {
    if (entry.size() > 1) {
      maxVotes += entry.size() - 1;
    }
  }
  return maxVotes;
}

bool collectVotes(int clientId, std::string &accumulatedText,
                  Gamestate &gameState,
                  const std::vector<std::string> &categories,
                  std::size_t maxVotes,
                  VoteMap &voteScores,
                  std::mutex &voteMutex) {
  pollfd pollDescriptor{clientId, POLLIN, 0};
  bool receivingVotes = false;
  std::size_t receivedVotes = 0;
  std::set<std::pair<std::string, std::size_t>> submittedVotes;

  while (true) {
    std::chrono::steady_clock::time_point votingDeadline;
    {
      std::lock_guard<std::mutex> lock(gameState.m);
      if (gameState.roundState != RoundState::VOTING) {
        return true;
      }
      votingDeadline = gameState.votingDeadline;
    }

    if (std::chrono::steady_clock::now() >= votingDeadline) {
      return true;
    }

    if (accumulatedText.find('\n') == std::string::npos) {
      pollDescriptor.revents = 0;
      const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 votingDeadline - std::chrono::steady_clock::now())
                                 .count();
      const int pollTimeout = static_cast<int>(std::clamp(
          remaining, std::chrono::milliseconds::rep{0},
          std::chrono::milliseconds::rep{100}));
      const int pollResult = poll(&pollDescriptor, 1, pollTimeout);
      if (pollResult < 0) {
        perror("Poll failed");
        return false;
      }
      if (pollResult == 0) {
        continue;
      }
      if (pollDescriptor.revents & (POLLHUP | POLLERR | POLLNVAL)) {
        return false;
      }
      if (!(pollDescriptor.revents & POLLIN)) {
        continue;
      }
    }

    std::string line;
    const ReadStatus status =
        readLineFromSocket(clientId, accumulatedText, line, 1);
    if (status == ReadStatus::ERROR ||
        (status == ReadStatus::SUCCESS && line == "EXIT")) {
      return false;
    }
    if (status != ReadStatus::SUCCESS) {
      continue;
    }

    if (line == "VOTES_START") {
      receivingVotes = true;
      continue;
    }
    

    if (line == "VOTES_END") {
      return true;
    }

    if (receivingVotes) {
      if (receivedVotes >= maxVotes) {
        continue;
      }

      std::string targetNick;
      std::size_t categoryIndex = 0;
      int delta = 0;
      if (parseVoteLine(line, targetNick, categoryIndex, delta,
                        categories.size())) {
        if (!submittedVotes.emplace(targetNick, categoryIndex).second) {
          continue;
        }
        std::lock_guard<std::mutex> lock(voteMutex);
        auto &scores = voteScores[targetNick];
        if (scores.size() <= categoryIndex) {
          scores.resize(categoryIndex + 1, 0);
        }
        scores[categoryIndex] += delta;
        ++receivedVotes;
      }
    }
  }
}

void calculateAndDisplayRanking(
    const std::vector<std::vector<std::string>> &messages,
    const VoteMap &voteScores, const std::vector<Player> &players,
    const std::vector<std::string> &categories) {
  std::map<std::string, std::vector<std::string>> answersByNick;
  std::map<std::string, int> pointsByNick;
  std::map<std::string, double> timeByNick;

  for (const Player &player : players) {
    if (!player.answersSubmitted && !player.votesSubmitted) {
      continue;
    }
    pointsByNick[player.nickname] = 0;
    timeByNick[player.nickname] = player.answerTime;
  }

  std::size_t maxCategoryCount = categories.size();
  for (const auto &entry : messages) {
    if (entry.empty()) {
      continue;
    }
    const std::string &nick = entry[0];
    if (pointsByNick.find(nick) == pointsByNick.end()) {
      continue;
    }

    std::vector<std::string> playerAnswers(entry.begin() + 1, entry.end());
    maxCategoryCount = std::max(maxCategoryCount, playerAnswers.size());
    answersByNick[nick] = std::move(playerAnswers);
  }

  std::cout << "\n===== PODSUMOWANIE OCEN I PUNKTOW =====" << std::endl;

  for (std::size_t categoryIterator = 0; categoryIterator < maxCategoryCount; ++categoryIterator) {
    const std::string categoryName =
        (categoryIterator < categories.size()) ? categories[categoryIterator]
                                                : "KATEGORIA_" + std::to_string(categoryIterator + 1);

    std::vector<std::pair<std::string, std::string>> validAnswers;
    std::map<std::string, int> answerFrequency;

    for (const auto &[nick, answers] : answersByNick) {
      if (categoryIterator >= answers.size() || answers[categoryIterator].empty()) {
        continue;
      }

      int voteSum = 0;
      const auto voteIt = voteScores.find(nick);
      if (voteIt != voteScores.end() && categoryIterator < voteIt->second.size()) {
        voteSum = voteIt->second[categoryIterator];
      }

      if (voteSum > 0) {
        validAnswers.emplace_back(nick, answers[categoryIterator]);
        answerFrequency[answers[categoryIterator]]++;
      }
    }

    std::cout << "Kategoria " << categoryName << ":" << std::endl;

    for (const auto &[nick, answers] : answersByNick) {
      const std::string answer =
          (categoryIterator < answers.size() && !answers[categoryIterator].empty()) ? answers[categoryIterator] : "-";

      int voteSum = 0;
      const auto voteIt = voteScores.find(nick);
      if (voteIt != voteScores.end() && categoryIterator < voteIt->second.size()) {
        voteSum = voteIt->second[categoryIterator];
      }

      int awardedPoints = 0;
      if (answer != "-" && voteSum > 0) {
        if (validAnswers.size() == 1) {
          awardedPoints = 15;
        } else if (answerFrequency[answer] == 1) {
          awardedPoints = 10;
        } else {
          awardedPoints = 5;
        }
        pointsByNick[nick] += awardedPoints;
      }

      std::cout << "  " << nick << ": [" << answer << "] (glosy: " << voteSum
                << ") -> +" << awardedPoints << " pkt" << std::endl;
    }
  }

  struct RankingEntry {
    std::string nickname;
    int points;
    double answerTime;
  };

  std::vector<RankingEntry> ranking;
  ranking.reserve(pointsByNick.size());
  for (const auto &[nick, pts] : pointsByNick) {
    ranking.push_back({nick, pts, timeByNick[nick]});
  }

  std::sort(ranking.begin(), ranking.end(),
            [](const RankingEntry &a, const RankingEntry &b) {
              if (a.points != b.points) {
                return a.points > b.points;
              }
              return a.answerTime < b.answerTime;
            });

  std::cout << "\n========== RANKING RUNDY ==========" << std::endl;
  for (std::size_t i = 0; i < ranking.size(); ++i) {
    std::cout << (i + 1) << ". " << ranking[i].nickname << " - "
              << ranking[i].points << " pkt (czas: " << std::fixed
              << std::setprecision(1) << ranking[i].answerTime << "s)"
              << std::endl;
  }
  std::cout << "===================================\n" << std::endl;
}
