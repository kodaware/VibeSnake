#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <vector>
#include <cstdlib>
#include <ctime>
#include <algorithm>

// ---- Grid configuration ----
constexpr int kWindowWidth = 800;
constexpr int kWindowHeight = 600;
constexpr int kCellSize = 20;
constexpr int kGridCols = kWindowWidth / kCellSize; // 40
constexpr int kGridRows = kWindowHeight / kCellSize; // 30
constexpr Uint64 kMoveIntervalMs = 125;

struct Cell {
	int x;
	int y;
};

// Draws a single grid cell as a filled rectangle in the given color.
static void DrawCell(SDL_Renderer* renderer, const Cell& cell,
	Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
	SDL_FRect rect;
	rect.x = static_cast<float>(cell.x * kCellSize);
	rect.y = static_cast<float>(cell.y * kCellSize);
	rect.w = static_cast<float>(kCellSize);
	rect.h = static_cast<float>(kCellSize);

	SDL_SetRenderDrawColor(renderer, r, g, b, a);
	SDL_RenderFillRect(renderer, &rect);
}

// Updates the window title bar to show the current score.
static void updateWindowTitle(SDL_Window* window, int score) {
	char titleBuffer[64];
	std::snprintf(titleBuffer, sizeof(titleBuffer), "Vibe Snake \xE2\x80\x94 Score: %d", score);
	SDL_SetWindowTitle(window, titleBuffer);
}

// Draws faint grid lines across the play field.
static void DrawGrid(SDL_Renderer* renderer) {
	SDL_SetRenderDrawColor(renderer, 28, 28, 36, 255);

	for (int col = 0; col <= kGridCols; ++col) {
		float x = static_cast<float>(col * kCellSize);
		SDL_RenderLine(renderer, x, 0.0f, x, static_cast<float>(kWindowHeight));
	}

	for (int row = 0; row <= kGridRows; ++row) {
		float y = static_cast<float>(row * kCellSize);
		SDL_RenderLine(renderer, 0.0f, y, static_cast<float>(kWindowWidth), y);
	}
}

// Returns a random cell on the grid that isn't currently occupied by the snake.
static Cell randomEmptyCell(const std::vector<Cell>& snake) {
	Cell candidate;
	do {
		candidate.x = rand() % kGridCols;
		candidate.y = rand() % kGridRows;
	} while (std::find_if(snake.begin(), snake.end(), [&](const Cell& segment) {
		return segment.x == candidate.x && segment.y == candidate.y;
		}) != snake.end());

	return candidate;
}

int main(int argc, char* argv[])
{
	// Seed the random number generator for apple placement.
	srand(static_cast<unsigned>(time(nullptr)));

	// Initialize SDL
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		SDL_Log("Failed to initialize SDL: %s", SDL_GetError());
		return 1;
	}
	SDL_Window* window = SDL_CreateWindow(
		"Vibe Snake", 
		kWindowWidth, kWindowHeight,
		0 // flags: 0 means a plain default window
	);
	if (!window)
	{
		SDL_Log("Failed to create window: %s", SDL_GetError());
		SDL_Quit();
		return 1;
	}
	SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
	if (!renderer)
	{
		SDL_Log("Failed to create renderer: %s", SDL_GetError());
		SDL_DestroyWindow(window);
		SDL_Quit();
		return 1;
	}	

	// ---- Game state (re-initialized by resetGame on startup and on reset) ----
	std::vector<Cell> snake;
	Cell apple{ 0, 0 };
	Cell direction{ 1, 0 };
	Cell pendingDirection{ 1, 0 };
	int score = 0;
	bool gameOver = false;

	auto resetGame = [&]() {
		snake = {
			{10, kGridRows / 2},
			{9,  kGridRows / 2},
			{8,  kGridRows / 2}
		};
		direction = { 1, 0 };
		pendingDirection = { 1, 0 };
		score = 0;
		gameOver = false;
		apple = randomEmptyCell(snake);
		updateWindowTitle(window, score);
	};

	resetGame();

	Uint64 lastMoveTime = SDL_GetTicks(); // get the current time in milliseconds

	bool running = true;
	SDL_Event event;

	while (running)
	{
		// -- Events --
		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_EVENT_QUIT)
			{
				running = false;
			}
			else if (event.type == SDL_EVENT_KEY_DOWN)
			{
				if (event.key.key == SDLK_ESCAPE)
				{
					running = false;
				}

				if (gameOver) {
					if (event.key.key == SDLK_R) {
						resetGame();
						lastMoveTime = SDL_GetTicks();
					}
					continue; // ignore direction input while game over
				}

				Cell requestedDir{ 0, 0 };
				bool hasRequest = true;

				switch (event.key.key) {
					case SDLK_UP:
					case SDLK_W:
						requestedDir = { 0, -1 };
						break;
					case SDLK_DOWN:
					case SDLK_S:
						requestedDir = { 0, 1 };
						break;
					case SDLK_LEFT:
					case SDLK_A:
						requestedDir = { -1, 0 };
						break;
					case SDLK_RIGHT:
					case SDLK_D:
						requestedDir = { 1, 0 };
						break;
					default:
						hasRequest = false;
						break;
				}

				// Ignore the request if it's a direct reversal of the snake's
				// current direction (compare against `direction`, not `pendingDirection`,
				// so mashing two keys in one tick can't sneak a reversal through).
				if (hasRequest) {
					bool isReversal = (requestedDir.x == -direction.x && requestedDir.y == -direction.y);
					if (!isReversal) {
						pendingDirection = requestedDir;
					}
				}
			}
		}

		// Advance the snake one cell every kMoveIntervalMs.
		Uint64 now = SDL_GetTicks();
		if (now - lastMoveTime >= kMoveIntervalMs)
		{
			lastMoveTime = now;

			// Apply the latest input once per tick, not per event.
			direction = pendingDirection;

			// Move the snake by adding a new head in the current direction and removing the tail.
			Cell newHead = { snake.front().x + direction.x, snake.front().y + direction.y };

			// Check for collisions with walls.
			bool hitWall = newHead.x < 0 || newHead.x >= kGridCols ||
				newHead.y < 0 || newHead.y >= kGridRows;

			// Check for collisions with itself. Excludes the last segment (the tail) because it will be removed this tick.
			bool hitSelf = std::find_if(snake.begin(), snake.end() - 1, [&](const Cell& segment) {
				return segment.x == newHead.x && segment.y == newHead.y;
				}) != snake.end() - 1;

			if (hitWall || hitSelf) {
				gameOver = true;
			}
			else {
				snake.insert(snake.begin(), newHead);

				// Check for apple collision. If the snake's head is on the apple, we don't pop the tail, effectively growing the snake.
				if (newHead.x == apple.x && newHead.y == apple.y)
				{
					score += 1;
					apple = randomEmptyCell(snake); // Move the apple to a new random position	

					// Don't pop the tail this tick, effectively growing the snake by one segment.
					updateWindowTitle(window, score);
					SDL_Log("Score: %d", score);
				}
				else 
				{
					snake.pop_back();
				}						
			}
		}

		// Clear to a dark blue-grey background.
		SDL_SetRenderDrawColor(renderer, 30, 30, 40, 255);
		SDL_RenderClear(renderer);

		// Subtle grid lines to make cell boundaries visible without distracting.
		DrawGrid(renderer);

		// Draw the apple (red).
		DrawCell(renderer, apple, 200, 40, 40, 255);  // Draw the apple (red).

		// Draw the snake (green).
		for (const Cell& segment : snake) {
			DrawCell(renderer, segment, 40, 180, 70, 255);
		}

		// Dim the screen with a semi-transparent overlay once the game is over.
		if (gameOver) {
			SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
			SDL_SetRenderDrawColor(renderer, 0, 0, 0, 160);
			SDL_FRect overlay{ 0.0f, 0.0f,
							   static_cast<float>(kWindowWidth),
							   static_cast<float>(kWindowHeight) };
			SDL_RenderFillRect(renderer, &overlay);
			SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
		}

		SDL_RenderPresent(renderer);

		SDL_Delay(16); // roughly 60 FPS cap since there's no movement yet
	}

	SDL_DestroyRenderer(renderer);
	SDL_DestroyWindow(window);
	SDL_Quit();

	return 0;
}