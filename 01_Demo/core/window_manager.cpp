#include "window_manager.hpp"

#include <utility>

namespace gui
{

WindowManager::WindowManager(WindowManagerConfig config)
    : m_backend(createPlatformBackend())
    , m_config(config)
{
}

WindowManager::WindowManager(std::unique_ptr<IPlatformBackend> backend, WindowManagerConfig config)
    : m_backend(std::move(backend))
    , m_config(config)
{
}

WindowManager::~WindowManager()
{
    shutdown();
}

bool WindowManager::initialize()
{
    if (m_initialized)
        return true;

    if (!m_backend)
        return false;

    if (!m_backend->initialize())
        return false;

    m_initialized = true;
    m_shouldQuit = false;
    return true;
}

void WindowManager::shutdown() noexcept
{
    if (!m_backend)
        return;

    for (auto& entry : m_entries)
    {
        if (entry.alive && entry.platformWindow)
        {
            m_backend->destroyWindow(entry.platformWindow);
            entry.platformWindow = nullptr;
            entry.nativeHandle = {};
            entry.alive = false;
            entry.generation = (entry.generation + 1 == 0) ? 1u : (entry.generation + 1);
        }
    }

    m_freeSlots.clear();
    m_entries.clear();
    m_activeCount = 0;

    if (m_initialized)
    {
        m_backend->shutdown();
        m_initialized = false;
    }
}

WindowHandle WindowManager::createWindow(const WindowDesc& desc)
{
    if (!m_initialized || !m_backend)
        return kInvalidWindowHandle;

    uint32_t slotIndex = 0;
    if (!m_freeSlots.empty())
    {
        slotIndex = m_freeSlots.back();
        m_freeSlots.pop_back();
    }
    else
    {
        slotIndex = static_cast<uint32_t>(m_entries.size());
        m_entries.emplace_back();
    }

    auto& entry = m_entries[slotIndex];
    const WindowHandle handle{ slotIndex, entry.generation };

    void* platformWindow = m_backend->createWindow(desc, handle);
    if (!platformWindow)
    {
        m_freeSlots.push_back(slotIndex);
        return kInvalidWindowHandle;
    }

    entry.platformWindow = platformWindow;
    entry.nativeHandle = m_backend->getNativeHandle(platformWindow);
    entry.clientExtent = m_backend->getClientExtent(platformWindow);
    entry.dpiScale = m_backend->getDpiScale(platformWindow);
    entry.mode = desc.mode;
    entry.minimized = m_backend->isMinimized(platformWindow);
    entry.focused = m_backend->isFocused(platformWindow);
    entry.cursorLocked = false;
    entry.alive = true;
    ++m_activeCount;

    return handle;
}

void WindowManager::destroyWindow(WindowHandle handle)
{
    WindowEntry* entry = findEntry(handle);
    if (!entry)
        return;

    void* platformWindow = entry->platformWindow;
    entry->platformWindow = nullptr;
    entry->nativeHandle = {};
    entry->alive = false;
    entry->cursorLocked = false;
    entry->generation = (entry->generation + 1 == 0) ? 1u : (entry->generation + 1);
    m_freeSlots.push_back(handle.index);
    --m_activeCount;

    if (platformWindow && m_backend)
        m_backend->destroyWindow(platformWindow);

    if (m_activeCount == 0 && m_config.quitWhenLastWindowCloses)
        m_shouldQuit = true;
}

bool WindowManager::isValid(WindowHandle handle) const noexcept
{
    return findEntry(handle) != nullptr;
}

void WindowManager::pollEvents()
{
    if (!m_initialized || !m_backend)
        return;

    m_backend->pollEvents([this](WindowEvent& event) {
        dispatchEvent(event);
    });
}

void WindowManager::waitEvents(uint32_t timeoutMs)
{
    if (!m_initialized || !m_backend)
        return;

    m_backend->waitEvents([this](WindowEvent& event) {
        dispatchEvent(event);
    }, timeoutMs);
}

void WindowManager::setEventCallback(EventCallback callback)
{
    m_callback = std::move(callback);
}

void WindowManager::showWindow(WindowHandle handle, bool visible)
{
    if (WindowEntry* entry = findEntry(handle))
        m_backend->showWindow(entry->platformWindow, visible);
}

void WindowManager::setTitle(WindowHandle handle, std::string_view titleUtf8)
{
    if (WindowEntry* entry = findEntry(handle))
        m_backend->setTitle(entry->platformWindow, titleUtf8);
}

void WindowManager::setSize(WindowHandle handle, uint32_t width, uint32_t height)
{
    if (WindowEntry* entry = findEntry(handle))
        m_backend->setSize(entry->platformWindow, width, height);
}

void WindowManager::setMode(WindowHandle handle, WindowMode mode)
{
    if (WindowEntry* entry = findEntry(handle))
    {
        if (entry->mode == mode)
            return;

        entry->mode = mode;
        m_backend->setMode(entry->platformWindow, mode);
    }
}

void WindowManager::toggleBorderlessFullscreen(WindowHandle handle)
{
    if (const WindowEntry* entry = findEntry(handle))
    {
        const WindowMode next = (entry->mode == WindowMode::Windowed)
            ? WindowMode::BorderlessFullscreen
            : WindowMode::Windowed;
        setMode(handle, next);
    }
}

void WindowManager::setCursorVisible(WindowHandle handle, bool visible)
{
    if (WindowEntry* entry = findEntry(handle))
        m_backend->setCursorVisible(entry->platformWindow, visible);
}

void WindowManager::setCursorLocked(WindowHandle handle, bool locked)
{
    if (WindowEntry* entry = findEntry(handle))
    {
        entry->cursorLocked = locked;
        m_backend->setCursorLocked(entry->platformWindow, locked);
    }
}

WindowExtent WindowManager::getClientExtent(WindowHandle handle) const noexcept
{
    if (const WindowEntry* entry = findEntry(handle))
        return entry->clientExtent;
    return {};
}

float WindowManager::getDpiScale(WindowHandle handle) const noexcept
{
    if (const WindowEntry* entry = findEntry(handle))
        return entry->dpiScale;
    return 1.0f;
}

WindowMode WindowManager::getMode(WindowHandle handle) const noexcept
{
    if (const WindowEntry* entry = findEntry(handle))
        return entry->mode;
    return WindowMode::Windowed;
}

NativeWindowHandle WindowManager::getNativeHandle(WindowHandle handle) const noexcept
{
    if (const WindowEntry* entry = findEntry(handle))
        return entry->nativeHandle;
    return {};
}

bool WindowManager::isMinimized(WindowHandle handle) const noexcept
{
    if (const WindowEntry* entry = findEntry(handle))
        return entry->minimized;
    return false;
}

bool WindowManager::isFocused(WindowHandle handle) const noexcept
{
    if (const WindowEntry* entry = findEntry(handle))
        return entry->focused;
    return false;
}

bool WindowManager::isCursorLocked(WindowHandle handle) const noexcept
{
    if (const WindowEntry* entry = findEntry(handle))
        return entry->cursorLocked;
    return false;
}

WindowManager::WindowEntry* WindowManager::findEntry(WindowHandle handle) noexcept
{
    if (!handle.isValid() || handle.index >= m_entries.size())
        return nullptr;

    WindowEntry& entry = m_entries[handle.index];
    if (!entry.alive || entry.generation != handle.generation)
        return nullptr;

    return &entry;
}

const WindowManager::WindowEntry* WindowManager::findEntry(WindowHandle handle) const noexcept
{
    if (!handle.isValid() || handle.index >= m_entries.size())
        return nullptr;

    const WindowEntry& entry = m_entries[handle.index];
    if (!entry.alive || entry.generation != handle.generation)
        return nullptr;

    return &entry;
}

void WindowManager::dispatchEvent(WindowEvent& event)
{
    // Update cached hot-path state before notifying the application so listeners
    // immediately observe consistent getters inside callbacks.
    if (WindowEntry* entry = findEntry(event.window))
    {
        switch (event.type)
        {
        case EventType::Resized:
            entry->clientExtent = { event.data.resize.width, event.data.resize.height };
            entry->minimized = (event.data.resize.width == 0 || event.data.resize.height == 0);
            break;

        case EventType::DpiChanged:
            entry->dpiScale = event.data.dpi.scale;
            if (event.data.dpi.width > 0 && event.data.dpi.height > 0)
                entry->clientExtent = { event.data.dpi.width, event.data.dpi.height };
            break;

        case EventType::Minimized:
            entry->minimized = true;
            break;

        case EventType::Maximized:
        case EventType::Restored:
            entry->minimized = false;
            break;

        case EventType::Focused:
            entry->focused = true;
            break;

        case EventType::FocusLost:
            entry->focused = false;
            entry->cursorLocked = false;
            break;

        default:
            break;
        }
    }

    if (m_callback)
        m_callback(event);

    // Default close lifecycle: listeners can intercept CloseRequested (e.g. unsaved-work
    // prompt in enterprise apps) by setting event.consumed = true.
    if (event.type == EventType::CloseRequested && !event.consumed && m_config.autoDestroyOnClose)
    {
        if (isValid(event.window))
            destroyWindow(event.window);
    }
    else if (event.type == EventType::Destroyed && isValid(event.window))
    {
        destroyWindow(event.window);
    }
}

} // namespace gui
