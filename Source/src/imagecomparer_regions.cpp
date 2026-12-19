#include "imagecomparer_internal.h"

#include <algorithm>

namespace imagecompare {
namespace detail {

namespace {

QVector<QRect> clusterMask(QVector<quint8>* mask,
                           int blockColumns,
                           int blockRows,
                           int blockWidth,
                           int blockHeight,
                           int imageWidth,
                           int imageHeight)
{
    QVector<QRect> regions;
    QVector<int> pending;
    for (int blockY = 0; blockY < blockRows; ++blockY) {
        for (int blockX = 0; blockX < blockColumns; ++blockX) {
            const int start = blockY * blockColumns + blockX;
            if (mask->at(start) != 1) {
                continue;
            }
            (*mask)[start] = 2;
            pending.clear();
            pending.append(start);
            int minimumX = blockX;
            int maximumX = blockX;
            int minimumY = blockY;
            int maximumY = blockY;
            for (int index = 0; index < pending.size(); ++index) {
                const int current = pending.at(index);
                const int currentX = current % blockColumns;
                const int currentY = current / blockColumns;
                minimumX = qMin(minimumX, currentX);
                maximumX = qMax(maximumX, currentX);
                minimumY = qMin(minimumY, currentY);
                maximumY = qMax(maximumY, currentY);
                for (int offsetY = -1; offsetY <= 1; ++offsetY) {
                    for (int offsetX = -1; offsetX <= 1; ++offsetX) {
                        const int neighborX = currentX + offsetX;
                        const int neighborY = currentY + offsetY;
                        if ((offsetX == 0 && offsetY == 0)
                            || neighborX < 0 || neighborX >= blockColumns
                            || neighborY < 0 || neighborY >= blockRows) {
                            continue;
                        }
                        const int neighbor = neighborY * blockColumns + neighborX;
                        if (mask->at(neighbor) == 1) {
                            (*mask)[neighbor] = 2;
                            pending.append(neighbor);
                        }
                    }
                }
            }
            const int left = minimumX * blockWidth;
            const int top = minimumY * blockHeight;
            const int right = qMin(imageWidth, (maximumX + 1) * blockWidth);
            const int bottom = qMin(imageHeight, (maximumY + 1) * blockHeight);
            regions.append(QRect(left, top, right - left, bottom - top));
        }
    }
    return regions;
}

} // namespace

void extractDifferenceRegions(const QVector<BlockStats>& blocks,
                              int blockColumns,
                              int blockRows,
                              int blockWidth,
                              int blockHeight,
                              int imageWidth,
                              int imageHeight,
                              QVector<QRect>* regionsOut,
                              QRect* salientBoundsOut)
{
    if (regionsOut) regionsOut->clear();
    if (salientBoundsOut) *salientBoundsOut = QRect();
    const int totalBlocks = blockColumns * blockRows;
    if (totalBlocks <= 0 || blocks.size() < totalBlocks || imageWidth <= 0 || imageHeight <= 0) {
        return;
    }

    QVector<quint8> activeMask(totalBlocks, 0);
    int activeCount = 0;
    for (int i = 0; i < totalBlocks; ++i) {
        if (blocks.at(i).diffCount > 0) {
            activeMask[i] = 1;
            ++activeCount;
        }
    }
    if (activeCount == 0) {
        return;
    }

    QVector<QRect> baseRegions = clusterMask(
        &activeMask, blockColumns, blockRows, blockWidth, blockHeight, imageWidth, imageHeight);

    const quint64 canvasArea = quint64(imageWidth) * quint64(imageHeight);
    quint64 largestArea = 0;
    for (const QRect& r : baseRegions) {
        largestArea = qMax(largestArea, quint64(r.width()) * quint64(r.height()));
    }

    // Detect full-frame noise collapse (e.g., 24 MP JPEG re-save ±1..5 jitter at tol=0):
    // if >=50% blocks are active and the largest connected box covers >=65% of the canvas,
    // separate high-energy salient edits from the background compression noise floor.
    if (activeCount * 2 >= totalBlocks && largestArea * 100 >= canvasArea * 65) {
        QVector<double> meanValues;
        QVector<int> maxValues;
        meanValues.reserve(activeCount);
        maxValues.reserve(activeCount);
        for (int i = 0; i < totalBlocks; ++i) {
            const BlockStats& st = blocks.at(i);
            if (st.diffCount > 0) {
                meanValues.append(static_cast<double>(st.diffSum) / static_cast<double>(st.diffCount));
                maxValues.append(static_cast<int>(st.maxDiff));
            }
        }
        std::sort(meanValues.begin(), meanValues.end());
        std::sort(maxValues.begin(), maxValues.end());
        const int p90Idx = qMin(meanValues.size() - 1, (meanValues.size() * 90) / 100);
        const double p90Mean = meanValues.at(p90Idx);
        const int p90Max = maxValues.at(p90Idx);

        auto trySalient = [&](double meanThresh, int maxThresh) -> QVector<QRect> {
            QVector<quint8> salientMask(totalBlocks, 0);
            int salientCount = 0;
            for (int i = 0; i < totalBlocks; ++i) {
                const BlockStats& st = blocks.at(i);
                if (st.diffCount == 0) continue;
                const double meanDiff = static_cast<double>(st.diffSum) / static_cast<double>(st.diffCount);
                if (meanDiff > meanThresh && static_cast<int>(st.maxDiff) > maxThresh) {
                    salientMask[i] = 1;
                    ++salientCount;
                }
            }
            if (salientCount == 0 || salientCount * 2 >= totalBlocks) {
                return {};
            }
            QVector<QRect> cand = clusterMask(
                &salientMask, blockColumns, blockRows, blockWidth, blockHeight, imageWidth, imageHeight);
            quint64 candArea = 0;
            for (const QRect& r : cand) {
                candArea += quint64(r.width()) * quint64(r.height());
            }
            if (candArea * 2 >= canvasArea) {
                return {};
            }
            return cand;
        };

        QVector<QRect> salient = trySalient(qMax(p90Mean * 3.0, 6.0), qMax(p90Max * 2, 16));
        if (salient.isEmpty()) {
            salient = trySalient(qMax(p90Mean * 2.0, 4.0), qMax(p90Max + 10, 14));
        }
        if (!salient.isEmpty()) {
            QRect bounds;
            for (const QRect& r : salient) {
                bounds = bounds.isNull() ? r : bounds.united(r);
            }
            if (regionsOut) *regionsOut = salient;
            if (salientBoundsOut) *salientBoundsOut = bounds;
            return;
        }
    }

    if (regionsOut) *regionsOut = baseRegions;
}

} // namespace detail
} // namespace imagecompare
