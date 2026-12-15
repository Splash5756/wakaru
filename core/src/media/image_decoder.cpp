#include "wakaru/media/image_decoder.hpp"

#if !defined(WAKARU_ENABLE_AVIF) || WAKARU_ENABLE_AVIF
#include <avif/avif.h>
#endif
#include <jpeglib.h>
#include <png.h>
#include <webp/decode.h>

#include <csetjmp>
#include <cstring>
#include <memory>

namespace wakaru::media {

namespace {

struct PngMemoryStream {
    const std::uint8_t* data = nullptr;
    std::size_t size = 0;
    std::size_t offset = 0;
};

void png_read_from_memory(png_structp png_ptr, png_bytep out_bytes, png_size_t count) {
    auto* stream = static_cast<PngMemoryStream*>(png_get_io_ptr(png_ptr));
    if (stream == nullptr || stream->offset + count > stream->size) {
        png_error(png_ptr, "Unexpected end of PNG stream");
        return;
    }
    std::memcpy(out_bytes, stream->data + stream->offset, count);
    stream->offset += count;
}

struct JpegErrorMgr {
    jpeg_error_mgr pub{};
    std::jmp_buf jmp_buf{};
    char message[JMSG_LENGTH_MAX]{};
};

void jpeg_error_exit_handler(j_common_ptr cinfo) {
    auto* err = reinterpret_cast<JpegErrorMgr*>(cinfo->err);
    (*cinfo->err->format_message)(cinfo, err->message);
    std::longjmp(err->jmp_buf, 1);
}

void jpeg_output_noop(j_common_ptr) {}

}  // namespace

ImageFormat detect_image_format(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4E &&
        bytes[3] == 0x47 && bytes[4] == 0x0D && bytes[5] == 0x0A && bytes[6] == 0x1A &&
        bytes[7] == 0x0A) {
        return ImageFormat::Png;
    }

    if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF) {
        return ImageFormat::Jpeg;
    }

    if (bytes.size() >= 12 && std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
        std::memcmp(bytes.data() + 8, "WEBP", 4) == 0) {
        return ImageFormat::WebP;
    }

    if (bytes.size() >= 12 && std::memcmp(bytes.data() + 4, "ftyp", 4) == 0) {
        const auto* brand = reinterpret_cast<const char*>(bytes.data() + 8);
        if (std::memcmp(brand, "avif", 4) == 0 || std::memcmp(brand, "avis", 4) == 0 ||
            std::memcmp(brand, "mif1", 4) == 0 || std::memcmp(brand, "miaf", 4) == 0) {
            return ImageFormat::Avif;
        }
    }

    return ImageFormat::Unknown;
}

bool NativeImageDecoder::can_decode(std::span<const std::uint8_t> bytes) const noexcept {
    return detect_image_format(bytes) != ImageFormat::Unknown;
}

Result<DecodedImage> NativeImageDecoder::decode(std::span<const std::uint8_t> encoded_bytes) const {
    if (encoded_bytes.empty()) {
        return Result<DecodedImage>::err(ErrorCode::InvalidArgument, "Image payload is empty");
    }

    switch (detect_image_format(encoded_bytes)) {
        case ImageFormat::Png:
            return decode_png(encoded_bytes);
        case ImageFormat::Jpeg:
            return decode_jpeg(encoded_bytes);
        case ImageFormat::WebP:
            return decode_webp(encoded_bytes);
        case ImageFormat::Avif:
            return decode_avif(encoded_bytes);
        case ImageFormat::Unknown:
        default:
            return Result<DecodedImage>::err(ErrorCode::UnsupportedFormat,
                                             "Unknown or unsupported image format");
    }
}

Result<DecodedImage> NativeImageDecoder::decode_png(std::span<const std::uint8_t> data) const {
    png_structp png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (png_ptr == nullptr) {
        return Result<DecodedImage>::err(ErrorCode::InternalError,
                                         "Failed to initialize libpng read struct");
    }

    png_infop info_ptr = png_create_info_struct(png_ptr);
    if (info_ptr == nullptr) {
        png_destroy_read_struct(&png_ptr, nullptr, nullptr);
        return Result<DecodedImage>::err(ErrorCode::InternalError,
                                         "Failed to initialize libpng info struct");
    }

    DecodedImage image;
    std::vector<png_bytep> row_pointers;
    PngMemoryStream stream{data.data(), data.size(), 0};

    if (setjmp(png_jmpbuf(png_ptr)) != 0) {
        png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
        return Result<DecodedImage>::err(ErrorCode::CorruptedData, "Failed to decode PNG image");
    }

    png_set_read_fn(png_ptr, &stream, png_read_from_memory);
    png_read_info(png_ptr, info_ptr);

    const png_uint_32 width = png_get_image_width(png_ptr, info_ptr);
    const png_uint_32 height = png_get_image_height(png_ptr, info_ptr);
    const png_byte color_type = png_get_color_type(png_ptr, info_ptr);
    const png_byte bit_depth = png_get_bit_depth(png_ptr, info_ptr);

    if (width == 0 || height == 0 || width > max_dimension_ || height > max_dimension_) {
        png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);
        return Result<DecodedImage>::err(ErrorCode::CorruptedData,
                                         "PNG dimensions out of allowed bounds");
    }

    if (bit_depth == 16) {
        png_set_strip_16(png_ptr);
    }
    if (color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_palette_to_rgb(png_ptr);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) {
        png_set_expand_gray_1_2_4_to_8(png_ptr);
    }
    if (png_get_valid(png_ptr, info_ptr, PNG_INFO_tRNS) != 0) {
        png_set_tRNS_to_alpha(png_ptr);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
        png_set_gray_to_rgb(png_ptr);
    }
    if (color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE) {
        png_set_filler(png_ptr, 0xFF, PNG_FILLER_AFTER);
    }

    png_read_update_info(png_ptr, info_ptr);

    image.width = width;
    image.height = height;
    image.stride = width * 4u;
    image.rgba_pixels.resize(static_cast<std::size_t>(image.stride) * height);

    row_pointers.resize(height);
    for (png_uint_32 y = 0; y < height; ++y) {
        row_pointers[y] = image.rgba_pixels.data() + static_cast<std::size_t>(y) * image.stride;
    }

    png_read_image(png_ptr, row_pointers.data());
    png_read_end(png_ptr, nullptr);
    png_destroy_read_struct(&png_ptr, &info_ptr, nullptr);

    return Result<DecodedImage>::ok(std::move(image));
}

Result<DecodedImage> NativeImageDecoder::decode_jpeg(std::span<const std::uint8_t> data) const {
    jpeg_decompress_struct cinfo{};
    JpegErrorMgr jerr{};

    cinfo.err = jpeg_std_error(&jerr.pub);
    jerr.pub.error_exit = jpeg_error_exit_handler;
    jerr.pub.output_message = jpeg_output_noop;

    DecodedImage image;
    std::vector<std::uint8_t> rgb_row;

    if (setjmp(jerr.jmp_buf) != 0) {
        jpeg_destroy_decompress(&cinfo);
        return Result<DecodedImage>::err(
            ErrorCode::CorruptedData,
            std::string("Failed to decode JPEG image: ") + jerr.message);
    }

    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, data.data(), static_cast<unsigned long>(data.size()));

    if (jpeg_read_header(&cinfo, TRUE) != JPEG_HEADER_OK) {
        jpeg_destroy_decompress(&cinfo);
        return Result<DecodedImage>::err(ErrorCode::CorruptedData, "Invalid JPEG header");
    }

    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);

    const std::uint32_t width = cinfo.output_width;
    const std::uint32_t height = cinfo.output_height;
    if (width == 0 || height == 0 || width > max_dimension_ || height > max_dimension_) {
        jpeg_destroy_decompress(&cinfo);
        return Result<DecodedImage>::err(ErrorCode::CorruptedData,
                                         "JPEG dimensions out of allowed bounds");
    }

    image.width = width;
    image.height = height;
    image.stride = width * 4u;
    image.rgba_pixels.resize(static_cast<std::size_t>(image.stride) * height);

    rgb_row.resize(static_cast<std::size_t>(width) * 3u);
    while (cinfo.output_scanline < height) {
        const std::uint32_t y = cinfo.output_scanline;
        JSAMPROW row_ptr = rgb_row.data();
        jpeg_read_scanlines(&cinfo, &row_ptr, 1);

        std::uint8_t* dst = image.rgba_pixels.data() + static_cast<std::size_t>(y) * image.stride;
        for (std::uint32_t x = 0; x < width; ++x) {
            dst[x * 4u + 0u] = rgb_row[x * 3u + 0u];
            dst[x * 4u + 1u] = rgb_row[x * 3u + 1u];
            dst[x * 4u + 2u] = rgb_row[x * 3u + 2u];
            dst[x * 4u + 3u] = 0xFFu;
        }
    }

    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);

    return Result<DecodedImage>::ok(std::move(image));
}

Result<DecodedImage> NativeImageDecoder::decode_webp(std::span<const std::uint8_t> data) const {
    int width = 0;
    int height = 0;
    if (WebPGetInfo(data.data(), data.size(), &width, &height) == 0) {
        return Result<DecodedImage>::err(ErrorCode::CorruptedData, "Invalid WebP header");
    }

    if (width <= 0 || height <= 0 || static_cast<std::uint32_t>(width) > max_dimension_ ||
        static_cast<std::uint32_t>(height) > max_dimension_) {
        return Result<DecodedImage>::err(ErrorCode::CorruptedData,
                                         "WebP dimensions out of allowed bounds");
    }

    DecodedImage image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    image.stride = image.width * 4u;
    image.rgba_pixels.resize(static_cast<std::size_t>(image.stride) * image.height);

    if (WebPDecodeRGBAInto(data.data(), data.size(), image.rgba_pixels.data(),
                           image.rgba_pixels.size(), static_cast<int>(image.stride)) == nullptr) {
        return Result<DecodedImage>::err(ErrorCode::CorruptedData, "Failed to decode WebP image");
    }

    return Result<DecodedImage>::ok(std::move(image));
}

Result<DecodedImage> NativeImageDecoder::decode_avif(std::span<const std::uint8_t> data) const {
#if defined(WAKARU_ENABLE_AVIF) && !WAKARU_ENABLE_AVIF
    (void)data;
    return Result<DecodedImage>::err(ErrorCode::UnsupportedFormat,
                                     "AVIF decoding is not enabled in this platform build");
#else
    struct AvifDecoderDeleter {
        void operator()(avifDecoder* d) const noexcept {
            if (d != nullptr) {
                avifDecoderDestroy(d);
            }
        }
    };

    std::unique_ptr<avifDecoder, AvifDecoderDeleter> decoder(avifDecoderCreate());
    if (!decoder) {
        return Result<DecodedImage>::err(ErrorCode::InternalError,
                                         "Failed to allocate AVIF decoder");
    }

    if (avifDecoderSetIOMemory(decoder.get(), data.data(), data.size()) != AVIF_RESULT_OK) {
        return Result<DecodedImage>::err(ErrorCode::CorruptedData, "Failed to bind AVIF memory IO");
    }

    const avifResult parse_res = avifDecoderParse(decoder.get());
    if (parse_res != AVIF_RESULT_OK) {
        return Result<DecodedImage>::err(
            ErrorCode::CorruptedData,
            std::string("Failed to parse AVIF: ") + avifResultToString(parse_res));
    }

    const avifResult next_res = avifDecoderNextImage(decoder.get());
    if (next_res != AVIF_RESULT_OK) {
        return Result<DecodedImage>::err(
            ErrorCode::CorruptedData,
            std::string("Failed to decode AVIF frame: ") + avifResultToString(next_res));
    }

    const avifImage* avif_img = decoder->image;
    if (avif_img == nullptr || avif_img->width == 0 || avif_img->height == 0 ||
        avif_img->width > max_dimension_ || avif_img->height > max_dimension_) {
        return Result<DecodedImage>::err(ErrorCode::CorruptedData,
                                         "AVIF dimensions out of allowed bounds");
    }

    DecodedImage image;
    image.width = avif_img->width;
    image.height = avif_img->height;
    image.stride = image.width * 4u;
    image.rgba_pixels.resize(static_cast<std::size_t>(image.stride) * image.height);

    avifRGBImage rgb{};
    avifRGBImageSetDefaults(&rgb, avif_img);
    rgb.depth = 8;
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.pixels = image.rgba_pixels.data();
    rgb.rowBytes = image.stride;

    const avifResult conv_res = avifImageYUVToRGB(avif_img, &rgb);
    if (conv_res != AVIF_RESULT_OK) {
        return Result<DecodedImage>::err(
            ErrorCode::CorruptedData,
            std::string("Failed to convert AVIF YUV to RGBA: ") + avifResultToString(conv_res));
    }

    return Result<DecodedImage>::ok(std::move(image));
#endif
}

}  // namespace wakaru::media
