#include "election_screen.hpp"

#include "common/text.hpp"

#include <algorithm>
#include <cctype>
#include <iostream>
#include <string>

namespace {
constexpr float CONTENT_TOP = 95.f;
constexpr float CONTENT_BOTTOM = 590.f;
constexpr float BUTTON_SIZE = 30.f;
constexpr float SUBMIT_WIDTH = 180.f;
constexpr float SUBMIT_HEIGHT = 70.f;
constexpr float SUBMIT_X = (800.f - SUBMIT_WIDTH) / 2.f;
constexpr sf::Color TEXT_COLOR(0x4a, 0x3f, 0x45);
constexpr sf::Color DIVIDER_COLOR(0x9a, 0x89, 0x70, 190);

std::string formatCategoryName(std::string name) {
  if (name.empty()) {
    return name;
  }
  name[0] = static_cast<char>(
      std::toupper(static_cast<unsigned char>(name[0])));
  for (std::size_t i = 1; i < name.size(); ++i) {
    name[i] = static_cast<char>(
        std::tolower(static_cast<unsigned char>(name[i])));
  }
  return name;
}
} 

ElectionScreen::ElectionScreen(const sf::Font &font)
    : font(font), backgroundTexture(std::make_unique<sf::Texture>()),
      likeTexture(std::make_unique<sf::Texture>()),
      dislikeTexture(std::make_unique<sf::Texture>()),
      submitTexture(std::make_unique<sf::Texture>()),
      votingTimerText(createText("20", font, 48, TEXT_COLOR, {30.f, 20.f})),
      submittedStatusText(createText(
          "Glosy wyslane! Oczekiwanie na innych graczy...", font, 22,
          TEXT_COLOR, {165.f, 520.f})) {
  backgroundSprite = generateImageSprite(
      *backgroundTexture, "../assets/graphics/election_background.png",
      {0.f, 0.f}, {800.f, 600.f});

  const bool likeLoaded =
      likeTexture->loadFromFile("../assets/graphics/like_button.png");
  if (!likeLoaded) {
    std::cerr << "Failed to load ../assets/graphics/like_button.png\n";
  }

  const bool dislikeLoaded =
      dislikeTexture->loadFromFile("../assets/graphics/dislike_button.png");
  if (!dislikeLoaded) {
    std::cerr << "Failed to load ../assets/graphics/dislike_button.png\n";
  }

  submitSprite = generateImageSprite(*submitTexture,
                                     "../assets/graphics/button.png",
                                     {SUBMIT_X, submitBaseY},
                                     {SUBMIT_WIDTH, SUBMIT_HEIGHT});

  verticalDivider.setSize({4.f, 400.f});
  verticalDivider.setPosition({315.f, 100.f});
  verticalDivider.setFillColor(DIVIDER_COLOR);

  loaded = backgroundSprite.has_value() && likeLoaded && dislikeLoaded &&
           submitSprite.has_value();
}

void ElectionScreen::updateVoteVisuals(AnswerRow &row) {
  switch (row.vote) {
  case VoteChoice::NONE:
    row.likeSprite.setColor(sf::Color(255, 255, 255, 255));
    row.dislikeSprite.setColor(sf::Color(255, 255, 255, 255));
    break;
  case VoteChoice::LIKE:
    row.likeSprite.setColor(sf::Color(255, 255, 255, 255));
    row.dislikeSprite.setColor(sf::Color(255, 255, 255, 95));
    break;
  case VoteChoice::DISLIKE:
    row.likeSprite.setColor(sf::Color(255, 255, 255, 95));
    row.dislikeSprite.setColor(sf::Color(255, 255, 255, 255));
    break;
  }
}

void ElectionScreen::sendVotes(AppContext &ctx) {
  ctx.netClient.sendLine("VOTES_START");
  for (const auto &block : playerBlocks) {
    for (std::size_t rowNumber = 0; rowNumber < block.rows.size(); ++rowNumber) {
      int delta = 0;
      if (block.rows[rowNumber].vote == VoteChoice::LIKE) {
        delta = 1;
      } else if (block.rows[rowNumber].vote == VoteChoice::DISLIKE) {
        delta = -1;
      }
      ctx.netClient.sendLine("VOTE " + block.nickname + "|" +
                             std::to_string(rowNumber) + "|" + std::to_string(delta));
    }
  }
  ctx.netClient.sendLine("VOTES_END");
  votesSubmitted = true;
}

void ElectionScreen::rebuildLayout(const AppContext &ctx) {
  playerBlocks.clear();
  scrollOffset = 0.f;
  votesSubmitted = false;

  const auto likeTexSize = likeTexture->getSize();
  const auto dislikeTexSize = dislikeTexture->getSize();
  const sf::Vector2f likeScale{
      likeTexSize.x > 0 ? BUTTON_SIZE / static_cast<float>(likeTexSize.x) : 1.f,
      likeTexSize.y > 0 ? BUTTON_SIZE / static_cast<float>(likeTexSize.y)
                        : 1.f};
  const sf::Vector2f dislikeScale{
      dislikeTexSize.x > 0 ? BUTTON_SIZE / static_cast<float>(dislikeTexSize.x)
                           : 1.f,
      dislikeTexSize.y > 0 ? BUTTON_SIZE / static_cast<float>(dislikeTexSize.y)
                           : 1.f};

  float currentY = 100.f;

  for (std::size_t answerIterator = 0; answerIterator < ctx.allAnswers.size(); ++answerIterator) {
    const PlayerAnswers &playerData = ctx.allAnswers[answerIterator];

    PlayerBlock block{
        playerData.nickname,
        createText(playerData.nickname + ":", font, 25, TEXT_COLOR,
                   {75.f, currentY}),
        currentY,
        {},
        sf::RectangleShape({740.f, 4.f}),
        0.f,
        false,
    };
    block.divider.setFillColor(DIVIDER_COLOR);

    currentY += 36.f;

    const std::size_t rowCount = playerData.answers.size();
    for (std::size_t rowNumber = 0; rowNumber < rowCount; ++rowNumber) {
      const std::string categoryLabel =
          (rowNumber < ctx.categories.size() ? formatCategoryName(ctx.categories[rowNumber])
                                     : "Kategoria " + std::to_string(rowNumber + 1)) +
          ":";
      const std::string answerLabel =
          !playerData.answers[rowNumber].empty() ? playerData.answers[rowNumber] : "-";

      sf::Sprite likeSprite(*likeTexture);
      likeSprite.setScale(likeScale);
      likeSprite.setPosition({610.f, currentY - 2.f});

      sf::Sprite dislikeSprite(*dislikeTexture);
      dislikeSprite.setScale(dislikeScale);
      dislikeSprite.setPosition({655.f, currentY - 2.f});

      block.rows.push_back(AnswerRow{
          createText(categoryLabel, font, 23, TEXT_COLOR, {115.f, currentY}),
          createText(answerLabel, font, 23, TEXT_COLOR, {345.f, currentY}),
          std::move(likeSprite),
          std::move(dislikeSprite),
          currentY,
          VoteChoice::NONE,
      });

      currentY += 38.f;
    }

    if (answerIterator + 1 < ctx.allAnswers.size()) {
      block.hasDivider = true;
      block.dividerBaseY = currentY + 6.f;
      block.divider.setPosition({30.f, block.dividerBaseY});
      currentY += 20.f;
    }

    playerBlocks.push_back(std::move(block));
  }

  playersBottomBaseY = currentY;
  submitBaseY = std::max(playersBottomBaseY + 12.f, 505.f);

  const float contentBottomY = submitBaseY + SUBMIT_HEIGHT + 12.f;
  maxScroll = std::max(0.f, contentBottomY - CONTENT_BOTTOM);
  applyScrollPositions();
  answersBuilt = true;
}

void ElectionScreen::applyScrollPositions() {
  for (auto &block : playerBlocks) {
    block.nicknameText.setPosition({75.f, block.headerBaseY - scrollOffset});
    for (auto &row : block.rows) {
      const float y = row.baseY - scrollOffset;
      row.categoryText.setPosition({115.f, y});
      row.answerText.setPosition({345.f, y});
      row.likeSprite.setPosition({610.f, y - 2.f});
      row.dislikeSprite.setPosition({655.f, y - 2.f});
    }
    if (block.hasDivider) {
      block.divider.setPosition({30.f, block.dividerBaseY - scrollOffset});
    }
  }

  const float submitY = submitBaseY - scrollOffset;
  if (submitSprite) {
    submitSprite->setPosition({SUBMIT_X, submitY});
  }
  submittedStatusText.setPosition({165.f, submitY + 20.f});

  const float dividerTop = 100.f;
  const float dividerBottom =
      std::min(playersBottomBaseY - scrollOffset, CONTENT_BOTTOM);
  const float dividerHeight = std::max(0.f, dividerBottom - dividerTop);
  verticalDivider.setPosition({315.f, dividerTop});
  verticalDivider.setSize({4.f, dividerHeight});
}

void ElectionScreen::onEnter(AppContext &ctx) {
  answersBuilt = false;
  votesSubmitted = false;
  votingStartTime = std::chrono::steady_clock::now();
  lastDisplayedVotingSeconds = 20;
  if (ctx.answersReceived) {
    rebuildLayout(ctx);
  }
}

void ElectionScreen::handleEvent(const sf::Event &event, AppContext &ctx) {
  if (const auto *wheelEvent =
          event.getIf<sf::Event::MouseWheelScrolled>()) {
    if (maxScroll > 0.f) {
      scrollOffset =
          std::clamp(scrollOffset - wheelEvent->delta * 30.f, 0.f, maxScroll);
      applyScrollPositions();
    }
    return;
  }

  if (votesSubmitted) {
    return;
  }

  if (const auto *mouseEvent = event.getIf<sf::Event::MouseButtonPressed>()) {
    if (mouseEvent->button == sf::Mouse::Button::Left) {
      const sf::Vector2i mousePos = sf::Mouse::getPosition(ctx.window);
      const sf::Vector2f mousePosF(mousePos);

      if (mousePosF.y < CONTENT_TOP || mousePosF.y > CONTENT_BOTTOM) {
        return;
      }

      // Przycisk wyslania ocenionych odpowiedzi na samym dole
      const float submitY = submitBaseY - scrollOffset;
      if (submitSprite && submitY >= CONTENT_TOP - 8.f &&
          submitY <= CONTENT_BOTTOM - 10.f &&
          submitSprite->getGlobalBounds().contains(mousePosF)) {
        sendVotes(ctx);
        return;
      }

      for (std::size_t p = 0; p < playerBlocks.size(); ++p) {
        for (std::size_t r = 0; r < playerBlocks[p].rows.size(); ++r) {
          AnswerRow &row = playerBlocks[p].rows[r];
          const float y = row.baseY - scrollOffset;
          if (y < CONTENT_TOP - 8.f || y > CONTENT_BOTTOM - BUTTON_SIZE) {
            continue;
          }

          if (row.likeSprite.getGlobalBounds().contains(mousePosF)) {
            row.vote = (row.vote == VoteChoice::LIKE) ? VoteChoice::NONE
                                                      : VoteChoice::LIKE;
            updateVoteVisuals(row);
            return;
          }
          if (row.dislikeSprite.getGlobalBounds().contains(mousePosF)) {
            row.vote = (row.vote == VoteChoice::DISLIKE) ? VoteChoice::NONE
                                                         : VoteChoice::DISLIKE;
            updateVoteVisuals(row);
            return;
          }
        }
      }
    }
  }
}

void ElectionScreen::update(AppContext &ctx) {
  if (!votesSubmitted) {
    constexpr int VOTING_TIME_SECONDS = 20;
    const auto elapsedTime = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::steady_clock::now() -
                             votingStartTime)
                             .count();
    const int remaining =
        std::max(0, VOTING_TIME_SECONDS - static_cast<int>(elapsedTime));
    if (remaining != lastDisplayedVotingSeconds) {
      lastDisplayedVotingSeconds = remaining;
      votingTimerText.setString(std::to_string(remaining));
    }
    if(elapsedTime >= 20) {
      votesSubmitted = true;
      sendVotes(ctx);
    }
  
  }

  if (ctx.answersReceived && !answersBuilt) {
    rebuildLayout(ctx);
  }
}

void ElectionScreen::draw(sf::RenderWindow &window) {
  if (backgroundSprite) {
    window.draw(*backgroundSprite);
  }

  if (!votesSubmitted) {
    window.draw(votingTimerText);
  }

  if (!playerBlocks.empty() && verticalDivider.getSize().y > 0.f) {
    window.draw(verticalDivider);
  }

  for (const auto &block : playerBlocks) {
    const float headerY = block.headerBaseY - scrollOffset;
    if (headerY >= CONTENT_TOP - 8.f && headerY <= CONTENT_BOTTOM - 26.f) {
      window.draw(block.nicknameText);
    }

    for (const auto &row : block.rows) {
      const float y = row.baseY - scrollOffset;
      if (y >= CONTENT_TOP - 8.f && y <= CONTENT_BOTTOM - BUTTON_SIZE) {
        window.draw(row.categoryText);
        window.draw(row.answerText);
        window.draw(row.likeSprite);
        window.draw(row.dislikeSprite);
      }
    }

    if (block.hasDivider) {
      const float divY = block.dividerBaseY - scrollOffset;
      if (divY >= CONTENT_TOP && divY <= CONTENT_BOTTOM) {
        window.draw(block.divider);
      }
    }
  }

  const float submitY = submitBaseY - scrollOffset;
  if (submitY >= CONTENT_TOP - 8.f && submitY <= CONTENT_BOTTOM - 10.f) {
    if (!votesSubmitted && submitSprite) {
      window.draw(*submitSprite);
    } else if (votesSubmitted) {
      window.draw(submittedStatusText);
    }
  }
}

std::vector<const sf::Sprite *>
ElectionScreen::getActiveButtons(const AppContext &ctx) const {
  (void)ctx;
  if (votesSubmitted) {
    return {};
  }

  std::vector<const sf::Sprite *> buttons;
  for (const auto &block : playerBlocks) {
    for (const auto &row : block.rows) {
      const float y = row.baseY - scrollOffset;
      if (y >= CONTENT_TOP - 8.f && y <= CONTENT_BOTTOM - BUTTON_SIZE) {
        buttons.push_back(&row.likeSprite);
        buttons.push_back(&row.dislikeSprite);
      }
    }
  }

  const float submitY = submitBaseY - scrollOffset;
  if (submitSprite && submitY >= CONTENT_TOP - 8.f &&
      submitY <= CONTENT_BOTTOM - 10.f) {
    buttons.push_back(&(*submitSprite));
  }

  return buttons;
}
