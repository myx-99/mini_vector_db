#!/bin/bash
# Install vector database modifications into Mini Vector DB project.
# Run from the mini_vector_db project root.

set -e

echo "=== Installing Mini Vector DB Extensions ==="

# Copy all modified source files
echo "Copying C++ engine files..."
cp -r vector_db/src/* src/

echo "Copying backend files..."
cp vector_db/backend/embedding_client.py backend/
cp vector_db/backend/vector_preprocessor.py backend/
cp vector_db/backend/vector_api.py backend/

echo "Copying frontend files..."
mkdir -p frontend/src/components
cp vector_db/frontend/src/components/VectorSearch.vue frontend/src/components/

echo ""
echo "=== Installation Complete ==="
echo ""
echo "Next steps:"
echo "1. Add to backend/main.py:"
echo "   from backend.vector_api import router as vector_router"
echo "   app.include_router(vector_router)"
echo ""
echo "2. Install Python dependencies:"
echo "   pip install sentence-transformers"
echo ""
echo "3. Rebuild the C++ engine:"
echo "   cd build && cmake .. && make -j$(nproc)"
echo ""
echo "4. Set environment variables (optional):"
echo "   export EMBEDDING_PROVIDER=openai  # or local"
echo "   export OPENAI_API_KEY=sk-...     # if using OpenAI"
