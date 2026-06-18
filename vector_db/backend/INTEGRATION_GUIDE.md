# Integration patch for backend/main.py
# Add these lines to your main.py:

# 1. Add import near the top:
# from backend.vector_api import router as vector_router

# 2. Add router after app = FastAPI(...):
# app.include_router(vector_router)

