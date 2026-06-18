"""
Embedding client for vector search.
Supports OpenAI API and local transformers-based models.

Local mode uses AutoModel + mean-pooling (no sentence-transformers dep)
to avoid the pyarrow/pandas segfault chain on Windows.
"""

import os
import json
import struct
import time
import logging
from typing import List, Optional

logger = logging.getLogger(__name__)


class EmbeddingClient:
    """Generate embeddings from text using OpenAI or local models.

    Local model: all-MiniLM-L6-v2 (384-dim, ~80 MB) via transformers + torch.
    OpenAI model: text-embedding-3-small (1536-dim, requires API key).
    """

    _LOCAL_MODEL_NAME = "sentence-transformers/all-MiniLM-L6-v2"

    def __init__(self, provider: str = "openai", model: str = None):
        self.provider = provider
        if provider == "openai":
            self.model = model or "text-embedding-3-small"
        else:
            self.model = model or self._LOCAL_MODEL_NAME
        self._local_tokenizer = None
        self._local_model = None
        self._local_dim = 384  # all-MiniLM-L6-v2 output dimension

    # ── Public API ──────────────────────────────────────────────

    def embed(self, texts: List[str]) -> List[List[float]]:
        """Generate embeddings for a list of texts.

        Returns list of float vectors, each L2-normalized.
        """
        if not texts:
            return []
        if self.provider == "openai":
            return self._embed_openai(texts)
        else:
            return self._embed_local(texts)

    def embed_single(self, text: str) -> List[float]:
        """Generate embedding for a single text."""
        results = self.embed([text])
        return results[0] if results else []

    def encode_vector(self, floats: List[float]) -> bytes:
        """Encode a float list to the Vector DB CHAR storage format.

        [dim: 4B uint32 LE][float_0: 4B]...[float_n-1: 4B]
        """
        dim = len(floats)
        return struct.pack(f"<I{dim}f", dim, *floats)

    def decode_vector(self, data: bytes) -> List[float]:
        """Decode Vector DB CHAR storage format back to float list."""
        if len(data) < 4:
            return []
        dim = struct.unpack("<I", data[:4])[0]
        expected_len = 4 + dim * 4
        data = data[:expected_len]
        if len(data) < 4 + dim * 4:
            return []
        fmt = f"<{dim}f"
        return list(struct.unpack(fmt, data[4:4 + dim * 4]))

    # ── OpenAI backend ──────────────────────────────────────────

    def _embed_openai(self, texts: List[str]) -> List[List[float]]:
        api_key = os.environ.get("OPENAI_API_KEY", "")
        if not api_key:
            raise RuntimeError("OPENAI_API_KEY environment variable not set")

        import urllib.request

        url = "https://api.openai.com/v1/embeddings"
        payload = json.dumps({
            "input": texts,
            "model": self.model,
            "encoding_format": "float"
        }).encode("utf-8")

        req = urllib.request.Request(url, data=payload, headers={
            "Authorization": f"Bearer {api_key}",
            "Content-Type": "application/json"
        })

        for attempt in range(3):
            try:
                with urllib.request.urlopen(req, timeout=30) as resp:
                    result = json.loads(resp.read().decode())
                    embeddings = []
                    for item in result["data"]:
                        embeddings.append(item["embedding"])
                    return embeddings
            except Exception as e:
                if attempt == 2:
                    raise RuntimeError(f"OpenAI API failed: {e}")
                time.sleep(2 ** attempt)

    # ── Local backend (transformers + torch, no sentence-transformers) ─

    def _embed_local(self, texts: List[str]) -> List[List[float]]:
        """Mean-pooling embedding via transformers AutoModel.

        Avoids sentence-transformers because importing it triggers a
        pyarrow/pandas segfault on Windows Python 3.13.
        """
        import torch

        tokenizer, model = self._get_local_model()

        inputs = tokenizer(
            texts,
            padding=True,
            truncation=True,
            return_tensors="pt",
            max_length=512,
        )
        with torch.no_grad():
            outputs = model(**inputs)

        # Mean pooling with attention mask
        mask = (
            inputs["attention_mask"]
            .unsqueeze(-1)
            .expand(outputs.last_hidden_state.size())
            .float()
        )
        pooled = torch.sum(outputs.last_hidden_state * mask, 1) / torch.clamp(
            mask.sum(1), min=1e-9
        )
        # L2 normalize
        pooled = torch.nn.functional.normalize(pooled, p=2, dim=1)

        return pooled.tolist()

    def _get_local_model(self):
        """Lazy-load tokenizer + model."""
        if self._local_model is None:
            from transformers import AutoTokenizer, AutoModel

            logger.info(f"Loading local model: {self._LOCAL_MODEL_NAME}")
            self._local_tokenizer = AutoTokenizer.from_pretrained(
                self._LOCAL_MODEL_NAME
            )
            self._local_model = AutoModel.from_pretrained(self._LOCAL_MODEL_NAME)
            logger.info("Local model loaded")
        return self._local_tokenizer, self._local_model


# Global instance
embedding_client = EmbeddingClient(
    provider=os.environ.get("EMBEDDING_PROVIDER", "local")
)
