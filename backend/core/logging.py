import logging
from typing import TextIO


def configure_logging(level: int = logging.WARNING, stream: TextIO | None = None) -> logging.Logger:
    logger = logging.getLogger("backend")
    logger.setLevel(level)
    logger.propagate = False
    if not logger.handlers:
        handler = logging.StreamHandler(stream)
        handler.setFormatter(logging.Formatter("%(asctime)s %(levelname)s %(name)s: %(message)s"))
        logger.addHandler(handler)
    return logger

