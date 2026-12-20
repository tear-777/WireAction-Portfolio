#pragma once

/**
 * @brief 座標だけを持つ頂点データです。
 */
struct VertexPosition
{
    // 位置
    float x;
    float y;
    float z;
};

/**
 * @brief 座標と頂点色を持つ頂点データです。
 *
 * BasicShaderで使用します。
 */
struct VertexPositionColor
{
    // 位置
    float x;
    float y;
    float z;

    // 色
    float red;
    float green;
    float blue;
    float alpha;
};

/**
 * @brief 座標とUV座標を持つ頂点データです。
 *
 * ライティングを使用しないテクスチャ描画で使用します。
 */
struct VertexPositionTexture
{
    // 位置
    float x;
    float y;
    float z;

    // UV座標
    float u;
    float v;
};

/**
 * @brief 座標と法線を持つ頂点データです。
 *
 * テクスチャを使用しないライティングで使用できます。
 */
struct VertexPositionNormal
{
    // 位置
    float x;
    float y;
    float z;

    // 法線
    float normalX;
    float normalY;
    float normalZ;
};

/**
 * @brief 座標、法線、UV座標を持つ頂点データです。
 *
 * 3Dモデルやライティング付きテクスチャ描画で使用します。
 */
struct VertexPositionNormalTexture
{
    // 位置
    float x;
    float y;
    float z;

    // 法線
    float normalX;
    float normalY;
    float normalZ;

    // UV座標
    float u;
    float v;
};

/**
 * @brief 座標、法線、頂点色、UV座標を持つ頂点データです。
 *
 * 頂点色、テクスチャ、ライティングをすべて使用する場合に使います。
 */
struct VertexPositionNormalColorTexture
{
    // 位置
    float x;
    float y;
    float z;

    // 法線
    float normalX;
    float normalY;
    float normalZ;

    // 色
    float red;
    float green;
    float blue;
    float alpha;

    // UV座標
    float u;
    float v;
};