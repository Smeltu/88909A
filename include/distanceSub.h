#ifndef __DISTANCESUB__
#define __DISTANCESUB__

using namespace vex;

class distanceSub : public vex::distance {

    private:
        double xOffset;
        double yOffset; 
        double angleOffsetDeg;
    public:
        distanceSub(int32_t index, double xOff = 0, double yOff = 0, double angleOff = 0):
            distance(index),
            xOffset(xOff), // +dx towards front of bot, +dy towards left of bot
            yOffset(yOff),
            angleOffsetDeg(angleOff) {}

        double dx() const { return xOffset; }
        double dy() const { return yOffset; }
        double angleDeg() const { return angleOffsetDeg; }

        double getDistance(distanceUnits units = inches) {
            return objectDistance(units);
        }
};

#endif