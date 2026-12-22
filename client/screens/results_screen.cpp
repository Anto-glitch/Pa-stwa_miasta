#include "results_screen.hpp"

#include "common/text.hpp"

#include <algorithm>
#include <string>

namespace {
// Obszar panelu, w ktorym przewijana jest lista graczy
constexpr float CONTENT_TOP = 234.f;
constexpr float CONTENT_BOTTOM = 543.f;

constexpr float FIRST_ROW_Y = 240.f;
constexpr float ROW_SPACING = 44.f;
constexpr float ROW_HEIGHT = 34.f;
constexpr float ROW_DIVIDER_OFFSET = 37.f;
constexpr float ROW_DIVIDER_HEIGHT = 3.f;

constexpr float NICKNAME_X = 184.f;
constexpr float NICKNAME_MAX_WIDTH = 262.f;
constexpr float POINTS_X = 492.f;
constexpr unsigned int TEXT_SIZE = 25;

// Linie tabeli: naglowek/lista oraz nickname/punkty
constexpr sf::Vector2f HEADER_DIVIDER_POSITION{166.f, 216.f};
constexpr sf::Vector2f HEADER_DIVIDER_SIZE{476.f, 11.f};
constexpr sf::Vector2f VERTICAL_DIVIDER_POSITION{458.f, 157.f};
constexpr sf::Vector2f VERTICAL_DIVIDER_SIZE{11.f, 386.f};
constexpr sf::Color DIVIDER_COLOR(0x84, 0x78, 0x75);

// Rysuje linie z zaokraglonymi koncami (pionowa lub pozioma)
void drawRoundedDivider(sf::RenderWindow &window, sf::Vector2f position,
                        sf::Vector2f size) {
  const float radius = std::min(size.x, size.y) / 2.f;
  const bool horizontal = size.x > size.y;
  const sf::Vector2f inset =
      horizontal ? sf::Vector2f{radius, 0.f} : sf::Vector2f{0.f, radius};

  sf::RectangleShape line(size - inset * 2.f);
  line.setPosition(position + inset);
  line.setFillColor(DIVIDER_COLOR);
  window.draw(line);

  sf::CircleShape cap(radius);
  cap.setFillColor(DIVIDER_COLOR);
  cap.setPosition(position);
  window.draw(cap);
  cap.setPosition(position + size - sf::Vector2f{radius * 2.f, radius * 2.f});
  window.draw(cap);
}
} // namespace

ResultsScreen::ResultsScreen(const sf::Font &font)
    : font(font), waitingTexture(std::make_unique<sf::Texture>()),
      backgroundTexture(std::make_unique<sf::Texture>()) {
  // Serwer wysyla RESULTS takze po zebraniu odpowiedzi, zanim powstanie
  // ranking - do tego czasu widoczne jest tlo ekranu gry
  waitingSprite = generateImageSprite(*waitingTexture,
                                      "../assets/graphics/gameScreen.png",
                                      {0.f, 0.f}, {800.f, 600.f});
  backgroundSprite = generateImageSprite(
      *backgroundTexture, "../assets/graphics/result_background.png",
      {0.f, 0.f}, {800.f, 600.f});
  loaded = waitingSprite.has_value() && backgroundSprite.has_value();
}

void ResultsScreen::rebuildLayout(const AppContext &ctx) {
  rows.clear();
  rows.reserve(ctx.ranking.size());
  scrollOffset = 0.f;

  // Ranking przychodzi z serwera juz posortowany malejaco po punktach
  float currentY = FIRST_ROW_Y;
  for (std::size_t i = 0; i < ctx.ranking.size(); ++i) {
    const PlayerResult &result = ctx.ranking[i];

    ResultRow row{
        createText(result.nickname, font, TEXT_SIZE, FONTCOLOR,
                   {NICKNAME_X, currentY}),
        createText(result.points, font, TEXT_SIZE, FONTCOLOR,
                   {POINTS_X, currentY}),
        currentY,
        sf::RectangleShape({HEADER_DIVIDER_SIZE.x, ROW_DIVIDER_HEIGHT}),
        currentY + ROW_DIVIDER_OFFSET,
        i + 1 < ctx.ranking.size(),
    };
    row.divider.setFillColor(DIVIDER_COLOR);

    // Dlugi nick jest zwezany, aby nie wszedl na kolumne z punktami
    const sf::FloatRect bounds = row.nicknameText.getLocalBounds();
    const float nicknameWidth = bounds.position.x + bounds.size.x;
    if (nicknameWidth > NICKNAME_MAX_WIDTH) {
      row.nicknameText.setScale({NICKNAME_MAX_WIDTH / nicknameWidth, 1.f});
    }

    rows.push_back(std::move(row));
    currentY += ROW_SPACING;
  }

  const float contentBottomY =
      rows.empty() ? FIRST_ROW_Y : rows.back().baseY + ROW_HEIGHT;
  maxScroll = std::max(0.f, contentBottomY - CONTENT_BOTTOM);
  applyScrollPositions();
  resultsBuilt = true;
}

void ResultsScreen::applyScrollPositions() {
  for (auto &row : rows) {
    const float y = row.baseY - scrollOffset;
    row.nicknameText.setPosition({NICKNAME_X, y});
    row.pointsText.setPosition({POINTS_X, y});
    row.divider.setPosition(
        {HEADER_DIVIDER_POSITION.x, row.dividerBaseY - scrollOffset});
  }
}

void ResultsScreen::onEnter(AppContext &ctx) {
  resultsBuilt = false;
  if (ctx.rankingReceived) {
    rebuildLayout(ctx);
  }
}

void ResultsScreen::handleEvent(const sf::Event &event, AppContext &ctx) {
  (void)ctx;
  if (const auto *wheelEvent = event.getIf<sf::Event::MouseWheelScrolled>()) {
    if (resultsBuilt && maxScroll > 0.f) {
      scrollOffset =
          std::clamp(scrollOffset - wheelEvent->delta * 30.f, 0.f, maxScroll);
      applyScrollPositions();
    }
  }
}

void ResultsScreen::update(AppContext &ctx) {
  if (ctx.rankingReceived && !resultsBuilt) {
    rebuildLayout(ctx);
  }
}

void ResultsScreen::draw(sf::RenderWindow &window) {
  if (!resultsBuilt) {
    if (waitingSprite) {
      window.draw(*waitingSprite);
    }
    return;
  }

  if (backgroundSprite) {
    window.draw(*backgroundSprite);
  }

  for (const auto &row : rows) {
    const float y = row.baseY - scrollOffset;
    if (y >= CONTENT_TOP && y + ROW_HEIGHT <= CONTENT_BOTTOM) {
      window.draw(row.nicknameText);
      window.draw(row.pointsText);
    }

    if (row.hasDivider) {
      const float divY = row.dividerBaseY - scrollOffset;
      if (divY >= CONTENT_TOP && divY + ROW_DIVIDER_HEIGHT <= CONTENT_BOTTOM) {
        window.draw(row.divider);
      }
    }
  }

  drawRoundedDivider(window, HEADER_DIVIDER_POSITION, HEADER_DIVIDER_SIZE);
  drawRoundedDivider(window, VERTICAL_DIVIDER_POSITION, VERTICAL_DIVIDER_SIZE);
}
