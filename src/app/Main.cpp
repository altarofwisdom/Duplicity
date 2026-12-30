#include "app/Bridge.h"

namespace {

/* Native menu bar; every command is forwarded to the web interface. */
class Menu : public juce::MenuBarModel, private juce::ApplicationCommandTarget {
public:
    explicit Menu(duplicity::Bridge& bridge) : bridge_(bridge)
    {
        // A native menu item only carries a shortcut when it is a command of a command manager.
        commands_.registerAllCommandsForTarget(this);
        commands_.setFirstCommandTarget(this);
        commands_.getKeyMappings()->addKeyPress(preferencesCommand, juce::KeyPress(',', juce::ModifierKeys::commandModifier, 0));
    }

    juce::StringArray getMenuBarNames() override { return { "File", "View" }; }

    juce::PopupMenu getMenuForIndex(int index, const juce::String&) override
    {
        juce::PopupMenu m;
        if (index == 0) {
            m.addItem(1, "Open Results...");
            m.addItem(2, "Save Results");
            m.addItem(3, "Save Results As...");
            m.addSeparator();
            m.addItem(4, "Export CSV...");
            m.addItem(5, "Export HTML...");
            m.addItem(6, "Export M3U...");
            m.addSeparator();
            m.addCommandItem(&commands_, preferencesCommand, "Preferences...");
        } else {
            m.addItem(8, "Folders");
            m.addItem(9, "Duplicates");
            m.addItem(10, "Audio Analysis");
        }
        return m;
    }

    void menuItemSelected(int id, int) override
    {
        static const char* commands[] = { "", "open", "save", "saveAs", "export:csv", "export:html", "export:m3u",
                                          "preferences", "view:folders", "view:audio", "view:analysis" };
        if (id > 0 && id <= 10) bridge_.menuCommand(commands[id]);
    }

private:
    static constexpr juce::CommandID preferencesCommand = 7;

    juce::ApplicationCommandTarget* getNextCommandTarget() override { return nullptr; }
    void getAllCommands(juce::Array<juce::CommandID>& all) override { all.add(preferencesCommand); }
    void getCommandInfo(juce::CommandID id, juce::ApplicationCommandInfo& info) override
    {
        if (id == preferencesCommand) info.setInfo("Preferences...", "Open the preferences", "Application", 0);
    }
    bool perform(const InvocationInfo& info) override
    {
        if (info.commandID != preferencesCommand) return false;
        bridge_.menuCommand("preferences");
        return true;
    }

    duplicity::Bridge& bridge_;
    juce::ApplicationCommandManager commands_;
};

class Window : public juce::DocumentWindow {
public:
    Window() : juce::DocumentWindow("Duplicity", juce::Colour(0xff16181d), juce::DocumentWindow::allButtons)
    {
        auto content = std::make_unique<duplicity::Bridge>();
        bridge_ = content.get();
        setUsingNativeTitleBar(true);
        setContentOwned(content.release(), false);
        setResizable(true, false);
        setResizeLimits(900, 560, 10000, 10000);
        centreWithSize(1440, 900);
        menu_ = std::make_unique<Menu>(*bridge_);
       #if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu(menu_.get());
       #else
        setMenuBar(menu_.get());
       #endif
        setVisible(true);
    }

    ~Window() override
    {
       #if JUCE_MAC
        juce::MenuBarModel::setMacMainMenu(nullptr);
       #else
        setMenuBar(nullptr);
       #endif
    }

    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }

private:
    duplicity::Bridge* bridge_ = nullptr;
    std::unique_ptr<Menu> menu_;
};

class Application : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "Duplicity"; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return juce::SystemStats::getEnvironmentVariable("DUPLICITY_DATA_DIR", {}).isNotEmpty(); }
    void initialise(const juce::String&) override { window_ = std::make_unique<Window>(); }
    void shutdown() override { window_.reset(); }

private:
    std::unique_ptr<Window> window_;
};

} // namespace

START_JUCE_APPLICATION(Application)
