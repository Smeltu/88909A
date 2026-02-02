#ifndef __DISTANCESUB__
#define __DISTANCESUB__

using namespace vex;

class distanceSub : public vex::distance {

    private:
        double xOffset;
        double yOffset; 
        double angleOffsetDeg;
        double distanceCal;
    public:
        distanceSub(int32_t index, double xOff = 0, double yOff = 0, double angleOff = 0, double dCal = 1):
            distance(index),
            xOffset(xOff), // +dx towards front of bot, +dy towards left of bot
            yOffset(yOff),
            angleOffsetDeg(angleOff),
            distanceCal(dCal) {}

        double dx() const { return xOffset; }
        double dy() const { return yOffset; }
        double angleDeg() const { return angleOffsetDeg; }

        double getDistance() {
            return objectDistance(distanceUnits::mm) * 0.0393700787 * distanceCal; // mm to inches
        }
};

#endif