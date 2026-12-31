// SPDX-License-Identifier: GPL-3.0-or-later
#include <infiltratr/file_providers_v1.h>
#include <infiltratr/graphics.h>

namespace {
// Only the test record belongs to this sample. Never claim a real PDF file.
constexpr char signature[] = "sample-document-pdf\n";
constexpr size_t prefix = sizeof signature - 1;

int32_t probe(const InfiltratrFileSourceV1 *source)
{
    if (!source || !source->read_at) return INFILTRATR_FILE_INVALID;
    if (source->size_bytes != prefix + 2) return INFILTRATR_FILE_NO_MATCH;
    char bytes[prefix];
    const auto status = source->read_at(source->context, 0, bytes, prefix);
    if (status != INFILTRATR_FILE_OK) return status;
    for (size_t i = 0; i < prefix; ++i)
        if (bytes[i] != signature[i]) return INFILTRATR_FILE_NO_MATCH;
    return INFILTRATR_FILE_OK;
}

// A bounded pool keeps each open independent without a runtime allocator.
struct Reader {
    bool busy;
    uint8_t data[2];
};
Reader readers[8]{};

void close_reader(void *handle)
{
    if (handle) __atomic_clear(&static_cast<Reader *>(handle)->busy, __ATOMIC_RELEASE);
}

int32_t open_reader(const InfiltratrFileSourceV1 *source, void **out, uint32_t *info)
{
    if (!out) return INFILTRATR_FILE_INVALID;
    *out = nullptr;
    if (!info) return INFILTRATR_FILE_INVALID;
    const auto status = probe(source);
    if (status != INFILTRATR_FILE_OK) return status;
    uint8_t data[2];
    const auto result = source->read_at(source->context, prefix, data, sizeof data);
    if (result != INFILTRATR_FILE_OK) return result;
    for (auto &reader : readers) {
        if (__atomic_test_and_set(&reader.busy, __ATOMIC_ACQUIRE)) continue;
        reader.data[0] = data[0];
        reader.data[1] = data[1];
        *info = 2;
        *out = &reader;
        return INFILTRATR_FILE_OK;
    }
    return INFILTRATR_FILE_LIMIT;
}

int32_t paint(InfiltratrSurface *surface, uint8_t left, uint8_t right)
{
    if (!surface || !surface->pixels || !surface->width || !surface->height ||
        surface->width > surface->pixel_count / surface->height)
        return INFILTRATR_FILE_INVALID;
    const size_t split = surface->width / 2 + surface->width % 2;
    for (size_t y = 0; y < surface->height; ++y)
        for (size_t x = 0; x < surface->width; ++x) {
            const uint32_t grey = x < split ? left : right;
            surface->pixels[y * surface->width + x] = 0xff000000u | (grey * 0x010101u);
        }
    return INFILTRATR_FILE_OK;
}

int32_t page_size(void *handle, uint32_t page, InfiltratrPictureSizeV1 *size)
{
    if (!handle || !size) return INFILTRATR_FILE_INVALID;
    if (page >= 2) return INFILTRATR_FILE_END;
    *size = {1, 1};
    return INFILTRATR_FILE_OK;
}

int32_t render(void *handle, uint32_t page, InfiltratrSurface *surface)
{
    if (!handle) return INFILTRATR_FILE_INVALID;
    if (page >= 2) return INFILTRATR_FILE_END;
    const uint8_t grey = static_cast<Reader *>(handle)->data[page];
    return paint(surface, grey, grey);
}

constexpr InfiltratrDocumentProviderV1 make_table()
{
    InfiltratrDocumentProviderV1 api{};
    api.struct_size = sizeof api;
    api.abi_version = INFILTRATR_DOCUMENT_PROVIDER_ABI;
    api.id = "sample-document-pdf";
    api.name = "PDF sample";
    api.extensions = "";
    api.probe = probe;
    api.open = open_reader;
    api.page_size = page_size;
    api.render = render;
    api.close = close_reader;
    return api;
}
constexpr auto table = make_table();
} // namespace

extern "C" __attribute__((visibility("default")))
const InfiltratrDocumentProviderV1 *infiltratr_document_provider_v1(void)
{
    return &table;
}
