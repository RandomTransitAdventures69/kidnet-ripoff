class BackendError(Exception):
    """Base exception for expected backend failures."""


class ConfigurationError(BackendError):
    """Invalid or unreadable application configuration."""


class LifecycleError(BackendError):
    """An operation was attempted in the wrong application state."""


class NotFoundError(BackendError):
    """A requested local resource does not exist."""


class ValidationError(BackendError, ValueError):
    """Input data failed validation."""

