// LinkCheck.h : for the picture tests. The line in the corner, and on the classic view the signature, must be there, on top, and open the site (nothing is
// opened here: the action is swapped for a counter)
#pragma once
#include "Skin.h"
inline int checkLinks (juce::Component& editor, bool signature = false)
{
    std::vector<vg8skin::Link*> links;
    std::function<void (juce::Component&)> look = [&] (juce::Component& c) { if (auto* l = dynamic_cast<vg8skin::Link*> (&c)) if (l->isVisible() && l->hitTest (0, 0)) links.push_back (l); for (auto* k : c.getChildren()) look (*k); };
    look (editor);
    editor.setVisible (true);
    int bad = (int) links.size() != 1 + (signature && vg8skin::real());
    juce::String where;
    for (auto* l : links)
    {
        const auto r = editor.getLocalArea (l, l->getLocalBounds());
        const bool inside = editor.getLocalBounds().contains (r);
        bool top = true;
        for (auto q : { r.getCentre(), r.getTopLeft().translated (3, 3), r.getBottomRight().translated (-4, -4) }) top = top && editor.getComponentAt (q) == l;
        int opened = 0;
        const auto was = l->onOpen; l->onOpen = [&] { ++opened; };
        const auto at = l->getLocalBounds().getCentre().toFloat(); const auto now = juce::Time::getCurrentTime();
        const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, l, l, now, at, now, 1, false);
        l->mouseDown (e); l->mouseUp (e);
        l->onOpen = was;
        bad += ! inside || ! top || opened != 1;
        where << " " << r.toString() << (inside ? "" : " outside") << (top ? "" : " covered") << (opened == 1 ? "" : " dead") << ";";
    }
    printf ("%s  %s:%s\n", bad ? "FAIL" : "PASS", links.size() > 1 ? "signature and link" : "link", where.toRawUTF8());
    return bad != 0;
}
