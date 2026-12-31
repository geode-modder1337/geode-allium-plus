bool drawPopupPreview(
    CCDrawNode* node,
    std::vector<std::uint8_t> const& bytes,
    float width,
    float height
) {
    if (!node || bytes.empty() || width <= 0.f || height <= 0.f) {
        return false;
    }

    Image image;

    if (!decodeImage(bytes, image)) return false;

    node->clear();

    float scale = std::min(
        (width - 8.f) / image.width,
        (height - 8.f) / image.height
    );

    float drawWidth = image.width * scale;
    float drawHeight = image.height * scale;

    float left = (width - drawWidth) * 0.5f;
    float bottom = (height - drawHeight) * 0.5f;

    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            Color c = pixel(image, x, y);

            if (c.a < 0.03f) continue;

            float x0 = left + x * scale;
            float y0 = bottom + (image.height - y - 1) * scale;

            CCPoint points[4] = {
                ccp(x0, y0),
                ccp(x0 + scale + 0.2f, y0),
                ccp(x0 + scale + 0.2f, y0 + scale + 0.2f),
                ccp(x0, y0 + scale + 0.2f)
            };

            node->drawPolygon(
                points,
                4,
                ccc4f(
                    c.r / 255.f,
                    c.g / 255.f,
                    c.b / 255.f,
                    c.a
                ),
                0.f,
                ccc4f(0.f, 0.f, 0.f, 0.f)
            );
        }
    }

    return true;
}

} // namespace image_importer