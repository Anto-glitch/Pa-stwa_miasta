#pragma once

#include "generate_sprite.hpp"
#include "screen.hpp"

#include <SFML/Graphics.hpp>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class ElectionScreen : public Screen {
private:
  enum class VoteChoice {
    NONE,
    LIKE,
    DISLIKE,
  };

  struct AnswerRow {
    sf::Text categoryText;
    sf::Text answerText;
    sf::Sprite likeSprite;
    sf::Sprite dislikeSprite;
    float baseY = 0.f;
    VoteChoice vote = VoteChoice::NONE;
  };

  struct PlayerBlock {
    std::string nickname;
    sf::Text nicknameText;
    float headerBaseY = 0.f;
    std::vector<AnswerRow> rows;
    sf::RectangleShape divider;
    float dividerBaseY = 0.f;
    bool hasDivider = false;
  };

  const sf::Font &font;
  std::unique_ptr<sf::Texture> backgroundTexture;
  std::optional<sf::Sprite> backgroundSprite;
  std::unique_ptr<sf::Texture> likeTexture;
  std::unique_ptr<sf::Texture> dislikeTexture;
  std::unique_ptr<sf::Texture> submitTexture;
  std::optional<sf::Sprite> submitSprite;
  sf::Text votingTimerText;
  sf::Text submittedStatusText;

  sf::RectangleShape verticalDivider;
  std::vector<PlayerBlock> playerBlocks;
  std::chrono::steady_clock::time_point votingStartTime{};

  float playersBottomBaseY = 100.f;
  float submitBaseY = 500.f;
  float scrollOffset = 0.f;
  float maxScroll = 0.f;
  int lastDisplayedVotingSeconds = -1;
  bool answersBuilt = false;
  bool votesSubmitted = false;
  bool loaded = false;
  const int VOTING_TIME_SECONDS = 20;
  int elapsedTime = 0;

  void rebuildLayout(const AppContext &ctx);
  void applyScrollPositions();
  void updateVoteVisuals(AnswerRow &row);
  void sendVotes(AppContext &ctx);

public:
  explicit ElectionScreen(const sf::Font &font);

  bool isLoaded() const override { return loaded; }
  void onEnter(AppContext &ctx) override;
  void handleEvent(const sf::Event &event, AppContext &ctx) override;
  void update(AppContext &ctx) override;
  void draw(sf::RenderWindow &window) override;

  std::vector<const sf::Sprite *>
  getActiveButtons(const AppContext &ctx) const override;
};
