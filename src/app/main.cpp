#include "fl/game.hpp"
#include "fl/menu.hpp"
#include "fl/platform/launch.hpp"
#include "fl/surface.hpp"
#include "fl/version.hpp"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_pixels.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace
{

// The original game returns 1 on normal exit. Only --version returns 0.
constexpr int gameClosed = 1;
constexpr int startupOrDisplayFailure = 2;
constexpr int eventPoll_ms = 10;
constexpr int pausedPoll_ms = 100;
constexpr int sampleRate_Hz = 48'000;
constexpr int channels = 2;
constexpr int bytesPerFrame = channels * static_cast<int>(sizeof(float));

using AudioStream = std::unique_ptr<SDL_AudioStream, decltype(&SDL_DestroyAudioStream)>;
using Window = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
using Frame = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;

[[nodiscard]] Frame loadPng(std::span<const uint8_t> bytes)
{
    return {SDL_LoadPNG_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true), SDL_DestroySurface};
}

[[nodiscard]] bool loadMenuBackground(Bitmap & background)
{
    const auto image = loadPng(art::menuPng);

    if (!image || (image->w != canvas::width) || (image->h != canvas::height) ||
        !background.allocate(size_t{canvas::width} * canvas::height))
    {
        return false;
    }

    background.width = image->w;
    background.height = image->h;
    background.frames = 1;
    return SDL_ConvertPixels(image->w,
                             image->h,
                             image->format,
                             image->pixels,
                             image->pitch,
                             SDL_PIXELFORMAT_RGB565,
                             background.pixels,
                             canvas::width * sizeof(uint16_t));
}

[[nodiscard]] uint32_t gameTicks()
{
    // Gameplay timers rely on the original 32-bit millisecond rollover.
    return static_cast<uint32_t>(SDL_GetTicks());
}

[[nodiscard]] SDL_Rect viewport(int windowWidth, int windowHeight)
{
    int width = windowWidth;
    int height = windowHeight;
    const int64_t scaledWidth = static_cast<int64_t>(windowWidth) * canvas::height;
    const int64_t scaledHeight = static_cast<int64_t>(windowHeight) * canvas::width;

    if (scaledWidth > scaledHeight)
    {
        width = static_cast<int>(scaledHeight / canvas::height);
    }
    else
    {
        height = static_cast<int>(scaledWidth / canvas::width);
    }

    return {.x = (windowWidth - width) / 2, .y = (windowHeight - height) / 2, .w = width, .h = height};
}

[[nodiscard]] int gameKey(SDL_Keycode key)
{
    switch (key)
    {
        case SDLK_UP:
            return key_code::keyUp;

        case SDLK_DOWN:
            return key_code::keyDown;

        case SDLK_LEFT:
            return key_code::keyLeft;

        case SDLK_RIGHT:
            return key_code::keyRight;

        case SDLK_HOME:
            return key_code::keyHome;

        case SDLK_END:
            return key_code::keyEnd;

        case SDLK_LCTRL:
        case SDLK_RCTRL:
            return key_code::keyFire;

        default:
            return static_cast<int>(key);
    }
}

void dispatchCursor(Game & game, SDL_Window * window, const SDL_Event & event)
{
    const bool motion = event.type == SDL_EVENT_MOUSE_MOTION;
    const bool rightButton = !motion && (event.button.button == SDL_BUTTON_RIGHT);

    if (!motion && !rightButton && (event.button.button != SDL_BUTTON_LEFT))
    {
        return;
    }

    int windowWidth{};
    int windowHeight{};

    if (!SDL_GetWindowSize(window, &windowWidth, &windowHeight))
    {
        return;
    }

    const SDL_Rect view = viewport(windowWidth, windowHeight);
    int pixelX = static_cast<int>(motion ? event.motion.x : event.button.x) - view.x;
    int pixelY = static_cast<int>(motion ? event.motion.y : event.button.y) - view.y;

    if ((view.w <= 0) || (view.h <= 0))
    {
        return;
    }

    if ((pixelX < 0) || (pixelY < 0) || (pixelX >= view.w) || (pixelY >= view.h))
    {
        if (!motion)
        {
            scroll_bar::cancel(game);
        }
        else if (game.scrollHold.select == nullptr)
        {
            game.pressed = 0;
        }

        if (!motion ||
            ((game.scrollHold.select == nullptr) &&
             ((game.screen != Screen::Battle) && (game.screen != Screen::Deploy) && (game.screen != Screen::StrategicMap))))
        {
            return;
        }

        // A fast motion can cross the last game pixel into the letterbox.
        pixelX = std::clamp(pixelX, 0, view.w - 1);
        pixelY = std::clamp(pixelY, 0, view.h - 1);
    }

    const EventType buttonAction = (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) ? EventType::Down : EventType::Up;
    const bool shift = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0U;
    const unsigned modifiers = (shift ? static_cast<unsigned>(cursor_button::cursorShift) : 0U) |
                               (rightButton ? static_cast<unsigned>(cursor_button::cursorRight) : 0U);
    handleInput(&game,
                Input{
                    .type = motion ? EventType::Move : buttonAction,
                    .key = static_cast<int>(modifiers),
                    .x = pixelX == view.w - 1 ? canvas::width - 1 : pixelX * canvas::width / view.w,
                    .y = pixelY == view.h - 1 ? canvas::height - 1 : pixelY * canvas::height / view.h,
                });

    if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) && (game.scrollHold.select != nullptr))
    {
        // An idle window may have blocked in SDL_WaitEvent since the last timer poll.
        game.scrollHold.started = gameTicks();
    }
}

bool handleDisplayKey(SDL_Window * window, const SDL_KeyboardEvent & key)
{
    if ((key.key == SDLK_LALT) || (key.key == SDLK_RALT))
    {
        return true;
    }

    if (((key.mod & SDL_KMOD_ALT) == 0U) || ((key.key != SDLK_RETURN) && (key.key != SDLK_KP_ENTER)))
    {
        return false;
    }

    const bool fullscreen = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0U;

    if (!SDL_SetWindowFullscreen(window, !fullscreen))
    {
        std::cerr << "Cannot switch fullscreen mode: " << SDL_GetError() << '\n';
    }

    return true;
}

void dispatch(Game & game, SDL_Window * window, const SDL_Event & event, bool & pendingFire)
{
    switch (event.type)
    {
        case SDL_EVENT_QUIT:
            handleInput(&game, Input{.type = EventType::Quit});
            break;

        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            scroll_bar::cancel(game);
            game.session.view.cursorOnMap = false;
            game.session.view.edgeTicks = 0;
            break;

        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            pendingFire = false;
            handleInput(&game,
                        Input{.type = EventType::KeyboardFocus, .key = (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) ? 1 : 0});
            break;

        case SDL_EVENT_KEY_DOWN:
            // A tap fires; holding Ctrl while typing a code must not spend a shot.
            if ((game.screen == Screen::Battle) && (gameKey(event.key.key) == key_code::keyFire))
            {
                if (!event.key.repeat)
                {
                    pendingFire = true;
                }
                break;
            }

            pendingFire = false;
            if (!event.key.repeat && !handleDisplayKey(window, event.key))
            {
                handleInput(&game,
                            Input{.type = EventType::Key,
                                  .key = gameKey(event.key.key),
                                  .controlHeld = (event.key.mod & SDL_KMOD_CTRL) != 0U});
            }

            break;

        case SDL_EVENT_KEY_UP:
            if ((gameKey(event.key.key) == key_code::keyFire) && std::exchange(pendingFire, false) &&
                (game.screen == Screen::Battle))
            {
                handleInput(&game, Input{.type = EventType::Key, .key = key_code::keyFire});
            }

            break;

        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            dispatchCursor(game, window, event);
            break;

        default:
            break;
    }
}

[[nodiscard]] AudioStream openAudio()
{
    constexpr SDL_AudioSpec specification{.format = SDL_AUDIO_F32, .channels = channels, .freq = sampleRate_Hz};
    AudioStream audio{nullptr, SDL_DestroyAudioStream};

    if (SDL_InitSubSystem(SDL_INIT_AUDIO))
    {
        audio.reset(SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &specification, nullptr, nullptr));
    }

    return audio;
}

[[nodiscard]] bool fillAudioQueue(Game & game, SDL_AudioStream * audio)
{
    constexpr size_t framesPerBlock = 480;
    constexpr int blockBytes = framesPerBlock * bytesPerFrame;
    constexpr int targetBytes = 4 * blockBytes;
    int queuedBytes = SDL_GetAudioStreamQueued(audio);

    if (queuedBytes < 0)
    {
        return false;
    }

    std::array<float, framesPerBlock * channels> samples{};

    while (queuedBytes < targetBytes)
    {
        mixSamples(&game, samples.data(), framesPerBlock);

        if (!SDL_PutAudioStreamData(audio, samples.data(), blockBytes))
        {
            return false;
        }

        queuedBytes += blockBytes;
    }

    return true;
}

class Display
{
public:
    Display(Game & game, SDL_AudioStream * audio) : game_(game), audio_(audio)
    {
        if (const auto icon = loadPng(art::iconPng); window_ && icon)
        {
            SDL_SetWindowIcon(window_.get(), icon.get());
        }

        game_.display = this;
        game_.cinematicFrame = cinematicFrame;
        game_.cinematicAudio = cinematicAudio;
        game_.cinematicDelay = cinematicDelay;
    }

    // The cinematic callbacks borrow this exact address until they are detached.
    Display(const Display &) = delete;
    Display & operator=(const Display &) = delete;
    Display(Display &&) = delete;
    Display & operator=(Display &&) = delete;

    ~Display()
    {
        game_.cinematicFrame = nullptr;
        game_.cinematicAudio = nullptr;
        game_.cinematicDelay = nullptr;
        game_.display = nullptr;
    }

    [[nodiscard]] int run(const char * dataRoot, const char * options);

private:
    [[nodiscard]] bool present() const;
    void clearCinematicAudio();
    [[nodiscard]] bool waitForCinematicFrame(uint32_t deadline_ms, bool fading = false);
    [[nodiscard]] bool handleCinematicEvent(const SDL_Event & event, std::optional<uint64_t> & pausedAt_ms);
    static bool cinematicFrame(void * context, const char * name, unsigned number, uint32_t deadline_ms);
    static void cinematicAudio(void * context, const float * samples, int frames);
    static void cinematicDelay(void * context, uint32_t duration_ms);

    Game & game_;
    SDL_AudioStream * audio_;
    Window window_{SDL_CreateWindow(app::title, canvas::width, canvas::height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN),
                   SDL_DestroyWindow};
    Frame frame_{SDL_CreateSurfaceFrom(canvas::width,
                                       canvas::height,
                                       SDL_PIXELFORMAT_RGB24,
                                       &game_.surface.rgb,
                                       sizeof(game_.surface.rgb.front())),
                 SDL_DestroySurface};
    uint64_t cinematicStart_ms_{};
    bool cinematicFrameFinished_{};
    bool quit_{};
};

bool Display::present() const
{
    SDL_Surface * screen = SDL_GetWindowSurface(window_.get());

    if (screen == nullptr)
    {
        return false;
    }

    const SDL_Rect target = viewport(screen->w, screen->h);
    return SDL_FillSurfaceRect(screen, nullptr, 0) &&
           SDL_BlitSurfaceScaled(frame_.get(), nullptr, screen, &target, SDL_SCALEMODE_NEAREST) &&
           SDL_UpdateWindowSurface(window_.get());
}

void Display::clearCinematicAudio()
{
    // The video deadline can precede the last device period. Let the
    // stream drain, but never wait on a skip or indefinitely on a lost device.
    constexpr int drainLimit_ms = 50;
    if (cinematicFrameFinished_ && SDL_FlushAudioStream(audio_))
    {
        const uint64_t deadline_ms = SDL_GetTicks() + drainLimit_ms;

        while ((SDL_GetAudioStreamQueued(audio_) > 0) && (SDL_GetTicks() < deadline_ms))
        {
            SDL_Delay(1);
        }
    }

    cinematicFrameFinished_ = false;
    SDL_ClearAudioStream(audio_);
}

void Display::cinematicAudio(void * context, const float * samples, int frames)
{
    Display & display = *static_cast<Display *>(context);
    SDL_AudioStream * audio = display.audio_;

    if (audio == nullptr)
    {
        return;
    }

    if (samples == nullptr)
    {
        display.clearCinematicAudio();
        return;
    }

    // The decoder supplies at most 1,024 stereo frames per callback.
    SDL_PutAudioStreamData(audio, samples, frames * bytesPerFrame);
}

bool Display::cinematicFrame(void * context, [[maybe_unused]] const char * name, unsigned number, uint32_t deadline_ms)
{
    Display & display = *static_cast<Display *>(context);

    if (number == 1)
    {
        display.cinematicStart_ms_ = SDL_GetTicks();
    }

    display.cinematicFrameFinished_ = !display.quit_ && display.present() && display.waitForCinematicFrame(deadline_ms);
    return display.cinematicFrameFinished_;
}

void Display::cinematicDelay(void * context, uint32_t duration_ms)
{
    Display & display = *static_cast<Display *>(context);
    display.cinematicStart_ms_ = SDL_GetTicks();
    (void) display.waitForCinematicFrame(duration_ms, true);
}

bool Display::waitForCinematicFrame(uint32_t deadline_ms, bool fading)
{
    std::optional<uint64_t> pausedAt_ms;

    while (true)
    {
        const uint64_t now_ms = SDL_GetTicks();
        const uint64_t due_ms = cinematicStart_ms_ + deadline_ms;

        if (!pausedAt_ms && (now_ms >= due_ms))
        {
            return true;
        }

        if (fading && !pausedAt_ms && (audio_ != nullptr) && !fillAudioQueue(game_, audio_))
        {
            return false;
        }

        const int limit_ms = fading ? eventPoll_ms : std::numeric_limits<int>::max();
        const int timeout_ms = pausedAt_ms ? pausedPoll_ms : static_cast<int>(std::min<uint64_t>(due_ms - now_ms, limit_ms));
        SDL_Event event{};

        if (SDL_WaitEventTimeout(&event, timeout_ms) && !handleCinematicEvent(event, pausedAt_ms))
        {
            return false;
        }
    }
}

bool Display::handleCinematicEvent(const SDL_Event & event, std::optional<uint64_t> & pausedAt_ms)
{
    switch (event.type)
    {
        case SDL_EVENT_QUIT:
            quit_ = true;
            return false;

        case SDL_EVENT_WINDOW_EXPOSED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            return present();

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            return pausedAt_ms || !cinematicSkip(Input{.type = EventType::Down});

        case SDL_EVENT_KEY_DOWN:
            return pausedAt_ms || event.key.repeat || handleDisplayKey(window_.get(), event.key) ||
                   !cinematicSkip(Input{.type = EventType::Key, .key = static_cast<int>(event.key.key)});

        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (pausedAt_ms)
            {
                return true;
            }

            pausedAt_ms = SDL_GetTicks();

            if (audio_ != nullptr)
            {
                SDL_PauseAudioStreamDevice(audio_);
            }

            return true;

        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            if (!pausedAt_ms)
            {
                return true;
            }

            cinematicStart_ms_ += SDL_GetTicks() - *pausedAt_ms;
            pausedAt_ms.reset();

            if (audio_ != nullptr)
            {
                SDL_ResumeAudioStreamDevice(audio_);
            }

            return true;

        default:
            return true;
    }
}

int Display::run(const char * dataRoot, const char * options)
{
    // A cold window surface can take longer to initialise than the first
    // Smacker audio packet lasts. Present black before starting either clock.
    if (!window_ || !frame_ || !present() || ((audio_ != nullptr) && !SDL_ResumeAudioStreamDevice(audio_)))
    {
        return startupOrDisplayFailure;
    }

    SDL_HideCursor();

    if (!loadMenuBackground(game_.background) || !startGame(&game_, dataRoot, options, gameTicks()))
    {
        return startupOrDisplayFailure;
    }

    uint32_t previous = game_.now;
    bool pendingFire = false;

    while (!quit_ && (game_.screen != Screen::Closed))
    {
        const uint32_t now = gameTicks();
        const uint32_t elapsed_ms = now - std::exchange(previous, now);
        const bool editing = ((game_.screen == Screen::SaveSlot) || (game_.screen == Screen::LoadSlot)) && game_.picker.editing;

        if (editing)
        {
            advanceCaret(&game_.picker, elapsed_ms);
        }

        pollGame(&game_, now);

        if ((audio_ != nullptr) && !fillAudioQueue(game_, audio_))
        {
            return startupOrDisplayFailure;
        }

        drawGame(&game_);

        if (!present())
        {
            return startupOrDisplayFailure;
        }

        const bool needsPolling =
            (audio_ != nullptr) || (game_.scrollHold.select != nullptr) || (game_.screen == Screen::Deploy) ||
            (game_.screen == Screen::Battle) || (game_.screen == Screen::StrategicMap) || (game_.screen == Screen::Codex) ||
            (game_.screen == Screen::CompanyScreen) || (static_cast<bool>(game_.picker.owners)) || editing;
        SDL_Event event{};

        if (needsPolling)
        {
            if (!SDL_WaitEventTimeout(&event, eventPoll_ms))
            {
                continue;
            }
        }
        else if (!SDL_WaitEvent(&event))
        {
            return startupOrDisplayFailure;
        }

        dispatch(game_, window_.get(), event, pendingFire);
    }

    return gameClosed;
}

struct SdlShutdown
{
    SdlShutdown() = default;
    SdlShutdown(const SdlShutdown &) = delete;
    SdlShutdown & operator=(const SdlShutdown &) = delete;
    SdlShutdown(SdlShutdown &&) = delete;
    SdlShutdown & operator=(SdlShutdown &&) = delete;
    ~SdlShutdown() { SDL_Quit(); }
};

} // namespace

int main(int argc, char ** argv)
{
    const std::span<const char * const> arguments{argv, static_cast<size_t>(argc)};

    if ((argc == 2) && (std::string_view{arguments.back()} == "--version"))
    {
        std::cout << app::title << ' ' << app::version << '\n';
        return 0;
    }

    if ((argc < 1) || (argc > 4))
    {
        const char * program = arguments.empty() ? "finally-liberated" : arguments.front();
        std::cerr << "Usage: " << program << " [DATA_ROOT [OPTIONS_INI [PRIVATE_SAVE_DIR]]]\n";
        return startupOrDisplayFailure;
    }

    platform::GamePaths paths;
    const char * dataRoot = nullptr;
    const char * options = nullptr;
    const char * saves = nullptr;

    if (argc == 1)
    {
        auto detected = platform::findGameFiles(platform::launchEnvironment());

        if (!detected)
        {
            std::cerr << detected.error() << '\n';
            return startupOrDisplayFailure;
        }

        paths = std::move(*detected);
        dataRoot = paths.data.c_str();
        options = paths.options.c_str();
        saves = paths.saves.c_str();
    }
    else
    {
        dataRoot = arguments.subspan(1).front();
        options = (argc >= 3) ? arguments.subspan(2).front() : nullptr;
        saves = (argc == 4) ? arguments.back() : nullptr;
    }

    const Application application{new (std::nothrow) Game{}};

    if (!application)
    {
        return startupOrDisplayFailure;
    }

    application->saves = saves;
    const SdlShutdown shutdown;
    SDL_SetAppMetadata(app::title, app::version, "finally-liberated");
    const bool video = SDL_Init(SDL_INIT_VIDEO);
    const AudioStream audio = video ? openAudio() : AudioStream{nullptr, SDL_DestroyAudioStream};
    application->audio_unavailable = !audio;
    int status = startupOrDisplayFailure;

    if (video)
    {
        Display display{*application, audio.get()};
        status = display.run(dataRoot, options);
    }

    if (status == startupOrDisplayFailure)
    {
        std::cerr << "Native startup or display failed: " << SDL_GetError() << '\n';
    }

    return status;
}
