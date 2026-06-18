"""
Embedding client for vector search.
Supports OpenAI API and local sentence-transformers fallback.
"""

import os
import json
import struct
import time
from typing import List, Optional


class EmbeddingClient:
    """Generate embeddings from text using OpenAI or local models."""

    def __init__(self, provider: str = "openai", model: str = None):
        self.provider = provider
        self.model = model or ("text-embedding-3-small" if provider == "openai" else "all-MiniLM-L6-v2")
        self._local_model = None

    def embed(self, texts: List[str]) -> List[List[float]]:
        """Generate embeddings for a list of texts.
        Returns list of float vectors.
        """
        if self.provider == "openai":
            return self._embed_openai(texts)
        elif self.provider == "local":
            return self._embed_local(texts)
        else:
            raise ValueError(f"Unknown provider: {self.provider}")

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
        return list(struct.unpack(f"<{dim}f", data[4:4 + dim * 4]))

    def _embed_openai(self, texts: List[str]) -> List[List[float]]:
        """Use OpenAI Embeddings API."""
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

    def _embed_local(self, texts: List[str]) -> List[List[float]]:
        """Use local sentence-transformers model."""
        try:
            from sentence_transformers import SentenceTransformer
        except ImportError:
            raise ImportError(
                "sentence-transformers not installed. "
                "Run: pip install sentence-transformers"
            )

        if self._local_model is None:
            self._local_model = SentenceTransformer(self.model)

        embeddings = self._local_model.encode(texts, normalize_embeddings=True)
        return [emb.tolist() for emb in embeddings]


# Global instance
embedding_client = EmbeddingClient(provider=os.environ.get("EMBEDDING_PROVIDER", "local"))
