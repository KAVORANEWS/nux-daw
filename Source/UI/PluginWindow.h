#pragma once

#include "../Engine/Track.h"
#include "NuxLookAndFeel.h"

namespace nux
{
    /** Floating window hosting a VST3 plugin's editor (or a generic parameter UI). */
    class PluginWindow : public juce::DocumentWindow
    {
    public:
        PluginWindow (Track& t, Track::PluginSlot slot, std::function<void()> closeFn)
            : juce::DocumentWindow (t.name + " - " + t.getPlugin (slot)->getName(), colours::panel,
                                    juce::DocumentWindow::closeButton),
              onClose (std::move (closeFn))
        {
            auto* p = t.getPlugin (slot);
            juce::AudioProcessorEditor* editor = p->hasEditor() ? p->createEditorIfNeeded() : nullptr;

            if (editor == nullptr)
                editor = new juce::GenericAudioProcessorEditor (*p);

            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            if (onClose)
                onClose();
        }

    private:
        std::function<void()> onClose;
    };

    /** Keeps track of open plugin windows (supports separate VST3i + VST3 FX windows per track). */
    class PluginWindowManager
    {
    public:
        using Key = std::pair<Track*, Track::PluginSlot>;

        static PluginWindowManager& get()
        {
            static PluginWindowManager instance;
            return instance;
        }

        void open (Track& t, Track::PluginSlot slot)
        {
            if (t.getPlugin (slot) == nullptr)
                return;

            const Key key { &t, slot };
            auto it = windows.find (key);
            if (it != windows.end())
            {
                it->second->toFront (true);
                return;
            }

            windows[key] = std::make_unique<PluginWindow> (t, slot, [key]
            {
                juce::MessageManager::callAsync ([key] { PluginWindowManager::get().close (key.first, key.second); });
            });
        }

        void close (Track* t, Track::PluginSlot slot)
        {
            windows.erase ({ t, slot });
        }

        void closeForTrack (Track* t)
        {
            windows.erase ({ t, Track::PluginSlot::instrument });
            windows.erase ({ t, Track::PluginSlot::effect });
        }

        void closeAll()
        {
            windows.clear();
        }

    private:
        std::map<Key, std::unique_ptr<PluginWindow>> windows;
    };
}
