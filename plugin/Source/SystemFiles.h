// The system files of the two units on disk (Documents\VG-8\System): reading and installing. Shared by all plugins.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../../core/firmware.h"

namespace systemfiles
{
    inline juce::File folder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("VG-8"); }
    inline juce::File system() { return folder().getChildFile ("System"); }

    inline std::vector<std::vector<uint8_t>> read (const juce::Array<juce::File>& files)
    {
        std::vector<std::vector<uint8_t>> out;
        const auto add = [&] (const juce::MemoryBlock& m) { auto* d = static_cast<const uint8_t*> (m.getData()); out.emplace_back (d, d + m.getSize()); };
        for (auto& f : files)
        {
            if (f.getSize() > 8 << 20) continue;
            if (f.hasFileExtension ("zip"))
            {
                juce::ZipFile z (f);
                for (int i = 0; i < z.getNumEntries(); ++i)
                    if (z.getEntry (i)->filename.endsWithIgnoreCase (".mid") || z.getEntry (i)->filename.endsWithIgnoreCase (".syx"))
                        if (std::unique_ptr<juce::InputStream> s { z.createStreamForEntry (i) })
                        {
                            juce::MemoryBlock m;
                            s->readIntoMemoryBlock (m, 8 << 20);
                            add (m);
                        }
            }
            else if (f.hasFileExtension ("mid;syx"))
            {
                juce::MemoryBlock m;
                if (f.loadFileAsData (m)) add (m);
            }
        }
        return out;
    }
    inline std::vector<std::vector<uint8_t>> installed() { return read (system().findChildFiles (juce::File::findFiles, true, "*.mid;*.syx;*.zip")); }

    struct Installed { bool got[2] {}; juce::String error; bool any() const { return got[0] || got[1]; } };
    inline Installed install (const juce::Array<juce::File>& files)
    {
        Installed r;
        juce::Array<juce::Array<juce::File>> sets;  // every zip by itself, all loose files together
        juce::Array<juce::File> loose;
        for (auto& f : files) if (f.hasFileExtension ("zip")) sets.add ({ f }); else if (f.hasFileExtension ("mid;syx")) loose.add (f);
        if (! loose.isEmpty()) sets.add (loose);
        if (sets.isEmpty()) { r.error = "No .MID, .syx or .zip file there."; return r; }
        for (auto& set : sets)
        {
            const auto data = read (set);
            bool any = false;
            for (const auto m : { vg8::Model::vg8, vg8::Model::ex })
            {
                const auto fw = vg8::buildFirmware (data, m);     // does not touch the running unit when the files are wrong
                if (! fw.ok()) { if (! any) r.error = fw.error; continue; }
                const auto to = m == vg8::Model::ex ? system().getChildFile ("EX") : system();
                to.createDirectory();
                for (auto& f : set) if (f.getParentDirectory() != to) f.copyFileTo (to.getChildFile (f.getFileName()));
                r.got[(int) m] = any = true;
            }
        }
        if (! r.any() && r.error.isEmpty()) r.error = "These are not the system files.";
        return r;
    }
}
