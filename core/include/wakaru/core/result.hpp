#pragma once

#include <cassert>
#include <string>
#include <utility>
#include <variant>

namespace wakaru {

enum class ErrorCode {
    Ok = 0,
    InvalidArgument,
    NotFound,
    AlreadyExists,
    PermissionDenied,
    IoError,
    DatabaseError,
    ArchiveError,
    UnsupportedFormat,
    CorruptedData,
    InternalError,
};

struct Error {
    ErrorCode code = ErrorCode::InternalError;
    std::string message;

    bool operator==(const Error&) const = default;
};

template <typename T>
class Result {
public:
    static Result ok(T value) {
        return Result(std::in_place_index<0>, std::move(value));
    }

    static Result err(Error error) {
        return Result(std::in_place_index<1>, std::move(error));
    }

    static Result err(ErrorCode code, std::string message) {
        return err(Error{code, std::move(message)});
    }

    [[nodiscard]] bool is_ok() const noexcept {
        return data_.index() == 0;
    }

    [[nodiscard]] bool is_err() const noexcept {
        return data_.index() == 1;
    }

    [[nodiscard]] explicit operator bool() const noexcept {
        return is_ok();
    }

    [[nodiscard]] T& value() & {
        assert(is_ok());
        return std::get<0>(data_);
    }

    [[nodiscard]] const T& value() const& {
        assert(is_ok());
        return std::get<0>(data_);
    }

    [[nodiscard]] T&& value() && {
        assert(is_ok());
        return std::get<0>(std::move(data_));
    }

    [[nodiscard]] const Error& error() const& {
        assert(is_err());
        return std::get<1>(data_);
    }

    [[nodiscard]] T value_or(T fallback) const& {
        return is_ok() ? std::get<0>(data_) : std::move(fallback);
    }

private:
    template <std::size_t I, typename... Args>
    explicit Result(std::in_place_index_t<I> idx, Args&&... args)
        : data_(idx, std::forward<Args>(args)...) {}

    std::variant<T, Error> data_;
};

template <>
class Result<void> {
public:
    static Result ok() {
        return Result(std::in_place_index<0>, std::monostate{});
    }

    static Result err(Error error) {
        return Result(std::in_place_index<1>, std::move(error));
    }

    static Result err(ErrorCode code, std::string message) {
        return err(Error{code, std::move(message)});
    }

    [[nodiscard]] bool is_ok() const noexcept {
        return data_.index() == 0;
    }

    [[nodiscard]] bool is_err() const noexcept {
        return data_.index() == 1;
    }

    [[nodiscard]] explicit operator bool() const noexcept {
        return is_ok();
    }

    [[nodiscard]] const Error& error() const& {
        assert(is_err());
        return std::get<1>(data_);
    }

private:
    template <std::size_t I, typename... Args>
    explicit Result(std::in_place_index_t<I> idx, Args&&... args)
        : data_(idx, std::forward<Args>(args)...) {}

    std::variant<std::monostate, Error> data_;
};

}  // namespace wakaru
