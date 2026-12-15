#pragma once

#include <JuceHeader.h>
#include <cstdint>
#include <deque>

class PdfChartViewer final : public juce::Component, private juce::Timer {
public:
    PdfChartViewer();

    std::function<void(int, int)> onPageChanged;

    void loadPdf(const juce::File& file, int initialPage = 0);
    void clear();
    void nextPage();
    void prevPage();
    void zoomBy(float factor);
    void fitPage();
    void setNightMode(bool enabled);
    bool isNightMode() const { return nightMode; }

    int getCurrentPage() const { return currentPage; }
    int getPageCount() const { return pageCount; }
    static void validatePdf(juce::File file, std::function<void(bool)> onValidated);

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    struct Renderer;
    struct Page {
        int index = 0;
        int count = 0;
        int requestedWidth = 0;
        juce::Image image;
    };

    void setPage(int page);
    void layoutPage();
    void timerCallback() override;
    void requestPage();
    void startRender(int page, int width, bool prefetch);
    void finishRender(std::uint64_t version, Page result, bool prefetch);
    void displayPage(const Page&);
    void applyImageDisplay();
    void prefetchNextPage();
    int desiredWidth() const;

    juce::Component canvas;
    juce::ImageComponent imageComponent;
    juce::Viewport viewport;
    std::shared_ptr<Renderer> renderer;
    std::deque<Page> cache;
    juce::Image visibleImage;
    juce::File loadedFile;
    juce::Time modifiedTime;
    juce::String statusText;
    std::uint64_t documentVersion = 0;
    int currentPage = 0;
    int pageCount = 0;
    int displayedWidth = 0;
    float zoom = 1.0f;
    bool nightMode = false;
    bool rendering = false;
    bool pending = false;
};
