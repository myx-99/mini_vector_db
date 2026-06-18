@echo off
echo === Installing Mini Vector DB Extensions ===

echo Copying C++ engine files...
xcopy /E /Y vector_db\src\* src\

echo Copying backend files...
copy /Y vector_db\backend\embedding_client.py backend\
copy /Y vector_db\backend\vector_preprocessor.py backend\
copy /Y vector_db\backend\vector_api.py backend\

echo Copying frontend files...
if not exist frontend\src\components mkdir frontend\src\components
copy /Y vector_db\frontend\src\components\VectorSearch.vue frontend\src\components\

echo.
echo === Installation Complete ===
echo Next: Add vector_api router to backend/main.py, rebuild C++ engine, run pip install sentence-transformers
