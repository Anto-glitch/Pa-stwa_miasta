#pragma once

#include <map>
#include <mutex>
#include <string>
#include <vector>

using namespace std;

struct Player {
  int socket_id;
  string nickname;
  bool ready;
  bool gameStarted;
  bool timeNotified;
  bool answersSubmitted;
  bool votesSubmitted;
  bool disconnected = false;
  double answerTime = 0;
};

enum class RoundState {
  WAITING_FOR_PLAYERS,
  GAME,
  VOTING
};

struct Gamestate {
  RoundState roundState;
  char random_letter;
  bool timerStarted;
  bool answersSent;
  mutex m;
  vector<Player> players;
};

void handleClient(int clientId, vector<vector<string>> &messages,
                  mutex &message_mutex,
                  map<string, vector<int>> &voteScores,
                  mutex &vote_mutex, Gamestate &gameState,
                  vector<string> categories);
