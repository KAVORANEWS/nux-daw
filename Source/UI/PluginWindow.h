#pragma once

#include "../Engine/Track.h"
#include "NuxLookAndFeel.h"

namespace nux
{
    /** Floating window hosting a VST3 plugin's editor (or a generic parameter UI). */
    class PluginWindow : public juce::DocumentWindow
    {
    public:
        PluginWindow (Track& t, std::function<void()> closeFn)
            : juce::DocumentWindow (t.name + " - " + t.getPlugin()->getName(), colours::panel,
                                    juce::DocumentWindow::closeButton),
              onClose (std::move (closeFn))
        {
            auto* p = t.getPlugin();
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

    /** Keeps track of open plugin windows (one per track). */
    class PluginWindowManager
    {
    public:
        static PluginWindowManager& get()
        {
            static PluginWindowManager instance;
            return instance;
        }

        void open (Track& t)
        {
            if (t.getPlugin() == nullptr)
                return;

            auto it = windows.find (&t);
            if (it != windows.end())
            {
                it->second->toFront (true);
                return;
            }

            Track* key = &t;
            windows[key] = std::make_unique<PluginWindow> (t, [key]
            {
                juce::MessageManager::callAsync ([key] { PluginWindowManager::get().close (key); });
            });
        }

        void close (Track* t)
        {
            windows.erase (t);
        }

        void closeAll()
        {
            windows.clear();
        }

    private:
        std::map<Track*, std::unique_ptr<PluginWindow>> windows;
    };
}
